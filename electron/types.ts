export interface RgbaColor {
  r: number;
  g: number;
  b: number;
  a: number;
}

export interface CanvasItemInfo {
  id: string;
  name: string;
  filePath: string;
  format: string;
  naturalWidth: number;
  naturalHeight: number;
  x: number;
  y: number;
  width: number;
  height: number;
  rotationDeg: number;
  opacity: number;
  zIndex: number;
  hasExif: boolean;
  exifStripped: boolean;
  visible: boolean;
  previewDataUrl?: string;
}

export interface WorkspaceBounds {
  minX: number;
  minY: number;
  maxX: number;
  maxY: number;
  estimatedWidth: number;
  estimatedHeight: number;
  hasContent: boolean;
}

export interface SnapSettings {
  snapToGrid: boolean;
  snapToImages: boolean;
  gridSize: number;
  threshold: number;
}

export interface GuideLine {
  orientation: "vertical" | "horizontal";
  position: number;
  start: number;
  end: number;
  source: "grid" | "image";
}

export interface SnapResult {
  x: number;
  y: number;
  width: number;
  height: number;
  snappedX: boolean;
  snappedY: boolean;
  guides: GuideLine[];
}

export interface ExifEntry {
  group: string;
  tagId: number;
  key: string;
  label: string;
  value: string;
}

export interface ExifData {
  hasExif: boolean;
  format: string;
  entries: ExifEntry[];
}

export interface ExportOptions {
  outputPath?: string;
  format: "png" | "jpeg" | "webp";
  quality: number;
  scale: number;
  transparentBackground: boolean;
  background: RgbaColor;
}

export interface SaveOptions {
  targetPath?: string;
  saveAs?: boolean;
  quality?: number;
  transparentBackground?: boolean;
  background?: RgbaColor;
}

export interface ExportResult {
  outputPath: string;
  width: number;
  height: number;
  bytesWritten: number;
  format: string;
}

export interface CanvasSnapshot {
  items: CanvasItemInfo[];
  bounds: WorkspaceBounds;
  snapSettings: SnapSettings;
  dirty: boolean;
}

export interface TransformPatch {
  x?: number;
  y?: number;
  width?: number;
  height?: number;
  rotationDeg?: number;
  opacity?: number;
  visible?: boolean;
}
