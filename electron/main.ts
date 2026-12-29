import { app, BrowserWindow, dialog, ipcMain, Menu, type IpcMainInvokeEvent } from "electron";
import fs from "fs";
import path from "path";
import { resolveImageSource, isTemporaryImage, type ImageSource } from "./utils/image_sources";
import { getNativeAddon } from "./native_adapter";
import { getLastImageDirectory, getSnapPreferences, updateSettings } from "./utils/settings";
import type { ExportOptions, SaveOptions, SnapSettings, TransformPatch } from "./types";

const APP_NAME = "Image manipulate";
app.setName(APP_NAME);

let mainWindow: BrowserWindow | null = null;

function resolveIconPath(): string | undefined {
  const candidates = [
    path.join(__dirname, "..", "assets", "icon.png"),
    path.join(process.resourcesPath ?? "", "assets", "icon.png")
  ];
  return candidates.find((p) => p && fs.existsSync(p));
}

function setupAppMenu(): void {
  if (process.platform !== "darwin") {
    Menu.setApplicationMenu(null);
    return;
  }
  const template: Electron.MenuItemConstructorOptions[] = [
    {
      label: APP_NAME,
      submenu: [
        { role: "about", label: `关于 ${APP_NAME}` },
        { type: "separator" },
        { role: "hide", label: `隐藏 ${APP_NAME}` },
        { role: "hideOthers", label: "隐藏其他" },
        { role: "unhide", label: "全部显示" },
        { type: "separator" },
        { role: "quit", label: `退出 ${APP_NAME}` }
      ]
    },
    {
      label: "编辑",
      submenu: [
        { role: "undo", label: "撤销" },
        { role: "redo", label: "重做" },
        { type: "separator" },
        { role: "cut", label: "剪切" },
        { role: "copy", label: "复制" },
        { role: "paste", label: "粘贴" },
        { role: "selectAll", label: "全选" }
      ]
    },
    {
      label: "窗口",
      submenu: [
        { role: "minimize", label: "最小化" },
        { role: "zoom", label: "缩放" },
        { role: "close", label: "关闭窗口" }
      ]
    }
  ];
  Menu.setApplicationMenu(Menu.buildFromTemplate(template));
}

function assertTrustedSender(event: IpcMainInvokeEvent): void {
  if (!mainWindow || event.sender !== mainWindow.webContents) {
    throw new Error("未授权的 IPC 调用来源");
  }
}

function createMainWindow(): void {
  const iconPath = resolveIconPath();
  mainWindow = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 1024,
    minHeight: 680,
    backgroundColor: "#141619",
    title: APP_NAME,
    icon: iconPath,
    titleBarStyle: process.platform === "darwin" ? "hiddenInset" : "default",
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true
    }
  });

  mainWindow.on("page-title-updated", (event) => {
    event.preventDefault();
    mainWindow?.setTitle(APP_NAME);
  });

  const devServerUrl = process.env.VITE_DEV_SERVER_URL;
  if (devServerUrl) {
    mainWindow.loadURL(devServerUrl);
  } else {
    mainWindow.loadFile(path.join(__dirname, "..", "dist", "index.html"));
  }

  mainWindow.on("closed", () => {
    mainWindow = null;
  });
}

function registerIpcHandlers(): void {
  const addon = getNativeAddon();
  addon.updateSnapSettings(getSnapPreferences());

  ipcMain.handle("canvas:open-files", async (event) => {
    assertTrustedSender(event);
    if (!mainWindow) return null;

    const defaultPath = await getLastImageDirectory();
    if (!mainWindow) return null;
    const result = await dialog.showOpenDialog(mainWindow, {
      title: "添加图片",
      defaultPath,
      properties: ["openFile", "multiSelections"],
      filters: [
        { name: "图片文件", extensions: ["png", "jpg", "jpeg", "webp", "tif", "tiff"] }
      ]
    });
    if (result.canceled || result.filePaths.length === 0) {
      return null;
    }
    updateSettings({ lastImageDirectory: path.dirname(result.filePaths[0]) });

    return importImages(result.filePaths);
  });

  async function importImages(sources: ImageSource[]) {
    const items = [];
    for (const source of sources) {
      try {
        const filePath = await resolveImageSource(source);
        const added = await addon.addImageFile(filePath);
        items.push(added.item);
      } catch {
        // Keep successfully imported items in sync with the native canvas.
      }
    }
    return { items, bounds: addon.getSnapshot(false).bounds, failed: sources.length - items.length };
  }

  ipcMain.handle("canvas:add-files", (event, sources: ImageSource[]) => {
    assertTrustedSender(event);
    if (!Array.isArray(sources)) throw new Error("无效的图片列表");
    return importImages(sources);
  });

  ipcMain.handle("canvas:remove-item", (event, itemId: string) => {
    assertTrustedSender(event);
    return addon.removeItem(itemId);
  });

  ipcMain.handle("canvas:clear-items", (event) => {
    assertTrustedSender(event);
    return addon.clearItems();
  });

  ipcMain.handle("canvas:update-transform", (event, itemId: string, patch: TransformPatch) => {
    assertTrustedSender(event);
    return addon.updateItemTransform(itemId, patch);
  });

  ipcMain.handle("canvas:reset-size", (event, itemId: string) => {
    assertTrustedSender(event);
    return addon.resetItemSize(itemId);
  });

  ipcMain.handle(
    "canvas:reorder-item",
    (event, itemId: string, direction: "front" | "back" | "forward" | "backward") => {
      assertTrustedSender(event);
      return addon.reorderItem(itemId, direction);
    }
  );

  ipcMain.handle("canvas:update-snap-settings", (event, settings: Partial<SnapSettings>) => {
    assertTrustedSender(event);
    const next = addon.updateSnapSettings(settings);
    updateSettings({ snapToGrid: next.snapToGrid, snapToImages: next.snapToImages });
    return next;
  });

  ipcMain.handle(
    "canvas:compute-snap",
    (
      event,
      args: {
        itemId: string;
        x: number;
        y: number;
        width: number;
        height: number;
        mode: "move" | "resize";
      }
    ) => {
      assertTrustedSender(event);
      return addon.computeSnap(args);
    }
  );

  ipcMain.handle("canvas:get-exif", (event, itemId: string) => {
    assertTrustedSender(event);
    return addon.getItemExif(itemId);
  });

  ipcMain.handle("canvas:strip-exif", async (event, itemId: string, persistToDisk: boolean) => {
    assertTrustedSender(event);
    return addon.stripItemExif(itemId, Boolean(persistToDisk));
  });

  ipcMain.handle("canvas:export", async (event, options: ExportOptions) => {
    assertTrustedSender(event);
    if (!mainWindow) return null;

    let outputPath = options.outputPath;
    if (!outputPath) {
      const ext = options.format === "jpeg" ? "jpg" : options.format;
      const saveDialog = await dialog.showSaveDialog(mainWindow, {
        title: "导出图片",
        defaultPath: `arranged.${ext}`,
        filters: [{ name: `${options.format.toUpperCase()} 图片`, extensions: [ext] }]
      });
      if (saveDialog.canceled || !saveDialog.filePath) {
        return null;
      }
      outputPath = saveDialog.filePath;
    }

    return addon.exportCanvas({
      outputPath,
      format: options.format,
      quality: options.quality,
      scale: options.scale,
      transparentBackground: options.transparentBackground,
      background: options.background
    });
  });

  ipcMain.handle("canvas:save", async (event, options: SaveOptions) => {
    assertTrustedSender(event);
    if (!mainWindow) return null;

    const snap = addon.getSnapshot(false);
    if (snap.items.length === 0) {
      throw new Error("画布为空，没有可保存的内容");
    }

    let targetPath = options.targetPath;
    const needsDialog = Boolean(options.saveAs) || (!targetPath &&
      (snap.items.length > 1 || isTemporaryImage(snap.items[0].filePath)));
    if (needsDialog) {
      const defaultName =
        snap.items.length === 1 ? snap.items[0].name : "arranged.png";
      const saveDialog = await dialog.showSaveDialog(mainWindow, {
        title: options.saveAs ? "另存为" : "保存图片",
        defaultPath: defaultName,
        filters: [
          { name: "PNG 图片", extensions: ["png"] },
          { name: "JPEG 图片", extensions: ["jpg", "jpeg"] },
          { name: "WebP 图片", extensions: ["webp"] }
        ]
      });
      if (saveDialog.canceled || !saveDialog.filePath) {
        return null;
      }
      targetPath = saveDialog.filePath;
    }

    return addon.saveCanvas({
      targetPath,
      quality: options.quality ?? 92,
      transparentBackground: options.transparentBackground ?? true,
      background: options.background ?? { r: 255, g: 255, b: 255, a: 255 }
    });
  });

  ipcMain.handle("canvas:get-snapshot", (event, includePreviews: boolean) => {
    assertTrustedSender(event);
    return addon.getSnapshot(includePreviews);
  });
}

app.whenReady().then(() => {
  app.setName(APP_NAME);
  setupAppMenu();
  const iconPath = resolveIconPath();
  if (process.platform === "darwin" && iconPath && app.dock) {
    app.dock.setIcon(iconPath);
  }
  registerIpcHandlers();
  createMainWindow();

  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) {
      createMainWindow();
    }
  });
});

app.on("window-all-closed", () => {
  if (process.platform !== "darwin") {
    app.quit();
  }
});
