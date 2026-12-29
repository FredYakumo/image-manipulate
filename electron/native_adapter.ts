import path from "path";
import fs from "fs";
import type {
  CanvasItemInfo,
  CanvasSnapshot,
  ExifData,
  ExportOptions,
  ExportResult,
  RgbaColor,
  SnapResult,
  SnapSettings,
  TransformPatch,
  WorkspaceBounds
} from "./types";

interface NativeAddon {
  addImageFile(filePath: string): Promise<{ item: CanvasItemInfo; bounds: WorkspaceBounds }>;
  removeItem(itemId: string): WorkspaceBounds;
  clearItems(): CanvasSnapshot;
  updateItemTransform(itemId: string, patch: TransformPatch): { item: CanvasItemInfo; bounds: WorkspaceBounds };
  resetItemSize(itemId: string): { item: CanvasItemInfo; bounds: WorkspaceBounds };
  reorderItem(itemId: string, direction: "front" | "back" | "forward" | "backward"): CanvasSnapshot;
  updateSnapSettings(settings: Partial<SnapSettings>): SnapSettings;
  computeSnap(args: {
    itemId: string;
    x: number;
    y: number;
    width: number;
    height: number;
    mode: "move" | "resize";
  }): SnapResult;
  getItemExif(itemId: string): ExifData;
  stripItemExif(itemId: string, persistToDisk: boolean): Promise<CanvasItemInfo>;
  exportCanvas(options: Required<ExportOptions>): Promise<ExportResult>;
  saveCanvas(options: {
    targetPath?: string;
    quality: number;
    transparentBackground: boolean;
    background: RgbaColor;
  }): Promise<ExportResult>;
  getSnapshot(includePreviews?: boolean): CanvasSnapshot;
}

function resolveAddonPath(): string {
  const candidates = [
    path.join(__dirname, "..", "native", "build", "Release", "image_manipulate_native.node"),
    path.join(process.resourcesPath ?? "", "native", "image_manipulate_native.node"),
    path.join(__dirname, "..", "native", "build", "Debug", "image_manipulate_native.node")
  ];
  for (const candidate of candidates) {
    if (candidate && fs.existsSync(candidate)) {
      return candidate;
    }
  }
  throw new Error(
    `未找到 C++ 原生模块 image_manipulate_native.node。已检查路径:\n${candidates.join("\n")}`
  );
}

let cachedAddon: NativeAddon | null = null;

export function getNativeAddon(): NativeAddon {
  if (!cachedAddon) {
    const addonPath = resolveAddonPath();
    // eslint-disable-next-line @typescript-eslint/no-require-imports
    cachedAddon = require(addonPath) as NativeAddon;
  }
  return cachedAddon;
}
