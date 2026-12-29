import type { CanvasItemInfo, TransformPatch } from "../types";

export interface Point {
  x: number;
  y: number;
}

export function degToRad(deg: number): number {
  return (deg * Math.PI) / 180;
}

export function radToDeg(rad: number): number {
  return (rad * 180) / Math.PI;
}

export function rotateVec(dx: number, dy: number, deg: number): Point {
  const r = degToRad(deg);
  const c = Math.cos(r);
  const s = Math.sin(r);
  return {
    x: dx * c - dy * s,
    y: dx * s + dy * c
  };
}

export function normalizeAngle(deg: number): number {
  let n = (deg + 180) % 360;
  if (n < 0) n += 360;
  return n - 180;
}

export function clamp(value: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, value));
}

export function matchMaximumSize(items: CanvasItemInfo[], field: "width" | "height") {
  const horizontal = field === "height";
  const axis = horizontal ? "x" : "y";
  const target = Math.max(...items.map((item) => item[field]));
  const ordered = [...items].sort((a, b) => a[axis] - b[axis]);
  const placed: { end: number; crossStart: number; crossEnd: number }[] = [];
  const updates: { id: string; patch: TransformPatch }[] = [];

  for (const item of ordered) {
    const scale = target / item[field];
    const width = horizontal ? item.width * scale : target;
    const height = horizontal ? target : item.height * scale;

    // Project the rotated rectangle onto the push axis and its perpendicular.
    const angle = degToRad(item.rotationDeg);
    const cos = Math.abs(Math.cos(angle));
    const sin = Math.abs(Math.sin(angle));
    const along = horizontal ? width : height;
    const across = horizontal ? height : width;
    const extent = along * cos + across * sin;
    const crossExtent = across * cos + along * sin;
    const crossCenter = (horizontal ? item.y : item.x) + across / 2;
    const crossStart = crossCenter - crossExtent / 2;
    const crossEnd = crossCenter + crossExtent / 2;
    const start = item[axis] + (along - extent) / 2;
    let next = start;
    for (const previous of placed) {
      if (crossStart < previous.crossEnd && crossEnd > previous.crossStart) {
        next = Math.max(next, previous.end);
      }
    }
    placed.push({ end: next + extent, crossStart, crossEnd });

    const patch: TransformPatch = scale === 1 ? {} : { width, height };
    if (next > start) patch[axis] = item[axis] + (next - start);
    if (scale !== 1 || next > start) updates.push({ id: item.id, patch });
  }
  return updates;
}
