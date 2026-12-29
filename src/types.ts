import type { ImageManipulateApi } from "../electron/preload";

export type {
  CanvasItemInfo,
  CanvasSnapshot,
  ExifData,
  ExifEntry,
  ExportOptions,
  ExportResult,
  GuideLine,
  RgbaColor,
  SaveOptions,
  SnapResult,
  SnapSettings,
  TransformPatch,
  WorkspaceBounds
} from "../electron/types";

declare global {
  interface Window {
    imageManipulate: ImageManipulateApi;
  }
}

export const api = window.imageManipulate;
