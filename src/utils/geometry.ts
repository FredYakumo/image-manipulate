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
