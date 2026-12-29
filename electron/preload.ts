import { contextBridge, ipcRenderer } from "electron";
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
  openImageFiles: (): Promise<{ items: CanvasItemInfo[]; bounds: WorkspaceBounds } | null> =>
    ipcRenderer.invoke("canvas:open-files"),
  addImagePaths: (filePaths: string[]): Promise<{ items: CanvasItemInfo[]; bounds: WorkspaceBounds }> =>
    ipcRenderer.invoke("canvas:add-paths", filePaths),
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
