import { contextBridge, ipcRenderer, webUtils } from "electron";
import type {
  CanvasItemInfo,
  CanvasSnapshot,
  ExifData,
  ExportOptions,
  ExportResult,
  SaveOptions,
  SnapResult,
  SnapSettings,
  TransformPatch,
  WorkspaceBounds
} from "./types";

const api = {
  openImageFiles: (): Promise<{ items: CanvasItemInfo[]; bounds: WorkspaceBounds; failed: number } | null> =>
    ipcRenderer.invoke("canvas:open-files"),
  addImageFiles: async (files: File[]): Promise<{ items: CanvasItemInfo[]; bounds: WorkspaceBounds; failed: number }> => {
    const sources = await Promise.all(files.map(async (file) => {
      const path = webUtils.getPathForFile(file);
      return path || { type: file.type, bytes: await file.arrayBuffer() };
    }));
    return ipcRenderer.invoke("canvas:add-files", sources);
  },
  removeItem: (itemId: string): Promise<WorkspaceBounds> =>
    ipcRenderer.invoke("canvas:remove-item", itemId),
  clearItems: (): Promise<CanvasSnapshot> =>
    ipcRenderer.invoke("canvas:clear-items"),
  updateItemTransform: (
    itemId: string,
    patch: TransformPatch
  ): Promise<{ item: CanvasItemInfo; bounds: WorkspaceBounds }> =>
    ipcRenderer.invoke("canvas:update-transform", itemId, patch),
  resetItemSize: (itemId: string): Promise<{ item: CanvasItemInfo; bounds: WorkspaceBounds }> =>
    ipcRenderer.invoke("canvas:reset-size", itemId),
  reorderItem: (
    itemId: string,
    direction: "front" | "back" | "forward" | "backward"
  ): Promise<CanvasSnapshot> => ipcRenderer.invoke("canvas:reorder-item", itemId, direction),
  updateSnapSettings: (settings: Partial<SnapSettings>): Promise<SnapSettings> =>
    ipcRenderer.invoke("canvas:update-snap-settings", settings),
  computeSnap: (args: {
    itemId: string;
    x: number;
    y: number;
    width: number;
    height: number;
    mode: "move" | "resize";
  }): Promise<SnapResult> => ipcRenderer.invoke("canvas:compute-snap", args),
  getItemExif: (itemId: string): Promise<ExifData> =>
    ipcRenderer.invoke("canvas:get-exif", itemId),
  stripItemExif: (itemId: string, persistToDisk: boolean): Promise<CanvasItemInfo> =>
    ipcRenderer.invoke("canvas:strip-exif", itemId, persistToDisk),
  exportCanvas: (options: ExportOptions): Promise<ExportResult | null> =>
    ipcRenderer.invoke("canvas:export", options),
  saveCanvas: (options?: SaveOptions): Promise<ExportResult | null> =>
    ipcRenderer.invoke("canvas:save", options ?? {}),
  getSnapshot: (includePreviews = true): Promise<CanvasSnapshot> =>
    ipcRenderer.invoke("canvas:get-snapshot", includePreviews)
};

contextBridge.exposeInMainWorld("imageManipulate", api);

export type ImageManipulateApi = typeof api;
