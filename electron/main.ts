import { app, BrowserWindow, dialog, ipcMain, type IpcMainInvokeEvent } from "electron";
import path from "path";
import { getNativeAddon } from "./native_adapter";
import type { ExportOptions, SaveOptions, SnapSettings, TransformPatch } from "./types";

let mainWindow: BrowserWindow | null = null;

function assertTrustedSender(event: IpcMainInvokeEvent): void {
  if (!mainWindow || event.sender !== mainWindow.webContents) {
    throw new Error("未授权的 IPC 调用来源");
  }
}

function createMainWindow(): void {
  mainWindow = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 1024,
    minHeight: 680,
    backgroundColor: "#141619",
    title: "图片编排",
    titleBarStyle: process.platform === "darwin" ? "hiddenInset" : "default",
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true
    }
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

  ipcMain.handle("canvas:open-files", async (event) => {
    assertTrustedSender(event);
    if (!mainWindow) return null;

    const result = await dialog.showOpenDialog(mainWindow, {
      title: "添加图片",
      properties: ["openFile", "multiSelections"],
      filters: [
        { name: "图片文件", extensions: ["png", "jpg", "jpeg", "webp", "tif", "tiff"] }
      ]
    });
    if (result.canceled || result.filePaths.length === 0) {
      return null;
    }

    const items = [];
    let bounds = addon.getSnapshot(false).bounds;
    for (const filePath of result.filePaths) {
      const added = await addon.addImageFile(filePath);
      items.push(added.item);
      bounds = added.bounds;
    }
    return { items, bounds };
  });

  ipcMain.handle("canvas:add-paths", async (event, filePaths: string[]) => {
    assertTrustedSender(event);
    const items = [];
    let bounds = addon.getSnapshot(false).bounds;
    for (const filePath of filePaths) {
      if (typeof filePath !== "string" || !filePath) continue;
      const added = await addon.addImageFile(filePath);
      items.push(added.item);
      bounds = added.bounds;
    }
    return { items, bounds };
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
    return addon.updateSnapSettings(settings);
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
    const needsDialog = Boolean(options.saveAs) || (!targetPath && snap.items.length > 1);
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
