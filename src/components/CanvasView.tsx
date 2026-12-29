import React, { useCallback, useEffect, useRef, useState } from "react";
import { Grid3x3, ImagePlus, Magnet, Maximize2, Minus, Plus } from "lucide-react";
import { api } from "../types";
import type { CanvasItemInfo, GuideLine, SnapSettings, TransformPatch, WorkspaceBounds } from "../types";
import { formatDimensions } from "../utils/format";
import { clamp, normalizeAngle, radToDeg, rotateVec } from "../utils/geometry";

interface CanvasViewProps {
  items: CanvasItemInfo[];
  bounds: WorkspaceBounds;
  selectedIds: string[];
  snapSettings: SnapSettings;
  onSelect: (id: string | null, toggle?: boolean) => void;
  onLocalTransform: (id: string, patch: Partial<CanvasItemInfo>) => void;
  onCommitTransform: (id: string, patch: TransformPatch) => void;
  onToggleSnapGrid: () => void;
  onToggleSnapImages: () => void;
  onOpenFiles: () => void;
  onDropFiles: (files: File[]) => void;
}

type DragKind =
  | "none"
  | "pan"
  | "move"
  | "rotate"
  | "resize-nw"
  | "resize-ne"
  | "resize-sw"
  | "resize-se"
  | "resize-n"
  | "resize-e"
  | "resize-s"
  | "resize-w";

interface DragState {
  kind: DragKind;
  itemId: string | null;
  startClientX: number;
  startClientY: number;
  origPanX: number;
  origPanY: number;
  origItem?: {
    x: number;
    y: number;
    width: number;
    height: number;
    rotationDeg: number;
    cx: number;
    cy: number;
    aspect: number;
  };
  startAngleDeg?: number;
  latestPatch?: TransformPatch;
}

const MIN_SIZE = 16;

export const CanvasView: React.FC<CanvasViewProps> = ({
  items,
  bounds,
  selectedIds,
  snapSettings,
  onSelect,
  onLocalTransform,
  onCommitTransform,
  onToggleSnapGrid,
  onToggleSnapImages,
  onOpenFiles,
  onDropFiles
}) => {
  const viewportRef = useRef<HTMLDivElement | null>(null);
  const [zoom, setZoom] = useState(0.6);
  const [pan, setPan] = useState({ x: 80, y: 80 });
  const [guides, setGuides] = useState<GuideLine[]>([]);
  const [isDraggingFile, setIsDraggingFile] = useState(false);
  const dragRef = useRef<DragState>({
    kind: "none",
    itemId: null,
    startClientX: 0,
    startClientY: 0,
    origPanX: 0,
    origPanY: 0
  });
  const snapPendingRef = useRef(false);

  const fitView = useCallback(() => {
    const el = viewportRef.current;
    if (!el) return;
    if (!bounds.hasContent) {
      setZoom(0.8);
      setPan({ x: el.clientWidth / 2 - 200, y: el.clientHeight / 2 - 150 });
      return;
    }
    const pad = 96;
    const availW = Math.max(100, el.clientWidth - pad * 2);
    const availH = Math.max(100, el.clientHeight - pad * 2);
    const bw = Math.max(1, bounds.maxX - bounds.minX);
    const bh = Math.max(1, bounds.maxY - bounds.minY);
    const nextZoom = clamp(Math.min(availW / bw, availH / bh), 0.1, 2.0);
    setZoom(nextZoom);
    setPan({
      x: (el.clientWidth - bw * nextZoom) / 2 - bounds.minX * nextZoom,
      y: (el.clientHeight - bh * nextZoom) / 2 - bounds.minY * nextZoom
    });
  }, [bounds]);

  // Fit view automatically when the first image is added
  const prevCountRef = useRef(0);
  useEffect(() => {
    if (prevCountRef.current === 0 && items.length > 0 && bounds.hasContent) {
      fitView();
    }
    prevCountRef.current = items.length;
  }, [items.length, bounds.hasContent, fitView]);

  const handleWheel = (e: React.WheelEvent<HTMLDivElement>) => {
    e.preventDefault();
    const rect = viewportRef.current?.getBoundingClientRect();
    if (!rect) return;
    const mouseX = e.clientX - rect.left;
    const mouseY = e.clientY - rect.top;

    if (e.ctrlKey || e.metaKey || Math.abs(e.deltaY) >= Math.abs(e.deltaX)) {
      const factor = e.deltaY < 0 ? 1.1 : 0.9;
      const nextZoom = clamp(zoom * factor, 0.08, 6);
      const worldX = (mouseX - pan.x) / zoom;
      const worldY = (mouseY - pan.y) / zoom;
      setZoom(nextZoom);
      setPan({
        x: mouseX - worldX * nextZoom,
        y: mouseY - worldY * nextZoom
      });
    } else {
      setPan((prev) => ({ x: prev.x - e.deltaX, y: prev.y - e.deltaY }));
    }
  };

  const beginDrag = (kind: DragKind, e: React.PointerEvent, item?: CanvasItemInfo) => {
    if (e.button !== 0 && kind !== "pan") return;
    e.stopPropagation();
    if (item && kind === "move" && e.shiftKey) {
      onSelect(item.id, true);
      return;
    }
    (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);

    if (item) {
      onSelect(item.id);
      const cx = item.x + item.width / 2;
      const cy = item.y + item.height / 2;
      const rect = viewportRef.current?.getBoundingClientRect();
      let startAngleDeg = 0;
      if (rect && kind === "rotate") {
        const mx = (e.clientX - rect.left - pan.x) / zoom;
        const my = (e.clientY - rect.top - pan.y) / zoom;
        startAngleDeg = radToDeg(Math.atan2(my - cy, mx - cx));
      }
      dragRef.current = {
        kind,
        itemId: item.id,
        startClientX: e.clientX,
        startClientY: e.clientY,
        origPanX: pan.x,
        origPanY: pan.y,
        origItem: {
          x: item.x,
          y: item.y,
          width: item.width,
          height: item.height,
          rotationDeg: item.rotationDeg,
          cx,
          cy,
          aspect: item.naturalWidth / Math.max(1, item.naturalHeight)
        },
        startAngleDeg,
        latestPatch: undefined
      };
    } else {
      onSelect(null);
      dragRef.current = {
        kind: "pan",
        itemId: null,
        startClientX: e.clientX,
        startClientY: e.clientY,
        origPanX: pan.x,
        origPanY: pan.y
      };
    }
  };

  const handlePointerMove = (e: React.PointerEvent) => {
    const state = dragRef.current;
    if (state.kind === "none") return;

    const dxScreen = e.clientX - state.startClientX;
    const dyScreen = e.clientY - state.startClientY;

    if (state.kind === "pan") {
      setPan({ x: state.origPanX + dxScreen, y: state.origPanY + dyScreen });
      return;
    }

    if (!state.itemId || !state.origItem) return;
    const orig = state.origItem;
    const dxWorld = dxScreen / zoom;
    const dyWorld = dyScreen / zoom;

    if (state.kind === "move") {
      const targetX = orig.x + dxWorld;
      const targetY = orig.y + dyWorld;

      if ((snapSettings.snapToGrid || snapSettings.snapToImages) && !snapPendingRef.current) {
        snapPendingRef.current = true;
        api
          .computeSnap({
            itemId: state.itemId,
            x: targetX,
            y: targetY,
            width: orig.width,
            height: orig.height,
            mode: "move"
          })
          .then((res) => {
            snapPendingRef.current = false;
            if (dragRef.current.kind !== "move" || dragRef.current.itemId !== state.itemId) return;
            const patch: TransformPatch = { x: res.x, y: res.y };
            dragRef.current.latestPatch = patch;
            onLocalTransform(state.itemId!, patch);
            setGuides(res.guides);
          })
          .catch(() => {
            snapPendingRef.current = false;
          });
      } else if (!snapSettings.snapToGrid && !snapSettings.snapToImages) {
        const patch: TransformPatch = { x: targetX, y: targetY };
        state.latestPatch = patch;
        onLocalTransform(state.itemId, patch);
        if (guides.length > 0) setGuides([]);
      }
      return;
    }

    if (state.kind === "rotate") {
      const rect = viewportRef.current?.getBoundingClientRect();
      if (!rect) return;
      const mx = (e.clientX - rect.left - pan.x) / zoom;
      const my = (e.clientY - rect.top - pan.y) / zoom;
      const angleNow = radToDeg(Math.atan2(my - orig.cy, mx - orig.cx));
      let nextAngle = orig.rotationDeg + (angleNow - (state.startAngleDeg ?? 0));
      if (e.shiftKey) {
        nextAngle = Math.round(nextAngle / 15) * 15;
      }
      nextAngle = normalizeAngle(nextAngle);
      const patch: TransformPatch = { rotationDeg: nextAngle };
      state.latestPatch = patch;
      onLocalTransform(state.itemId, patch);
      return;
    }

    // Resize: transform drag delta into the item's local unrotated axes
    const localDelta = rotateVec(dxWorld, dyWorld, -orig.rotationDeg);
    let nextW = orig.width;
    let nextH = orig.height;
    let localShiftX = 0;
    let localShiftY = 0;

    const isCorner =
      state.kind === "resize-nw" ||
      state.kind === "resize-ne" ||
      state.kind === "resize-sw" ||
      state.kind === "resize-se";

    if (isCorner) {
      // Diagonal drag proportional scaling (hold Shift to temporarily free-scale)
      const signX = state.kind.includes("e") ? 1 : -1;
      const signY = state.kind.includes("s") ? 1 : -1;
      const candW = Math.max(MIN_SIZE, orig.width + localDelta.x * signX);
      const candH = Math.max(MIN_SIZE, orig.height + localDelta.y * signY);

      if (e.shiftKey) {
        nextW = candW;
        nextH = candH;
      } else {
        const scaleW = candW / orig.width;
        const scaleH = candH / orig.height;
        const scale = Math.abs(scaleW - 1) >= Math.abs(scaleH - 1) ? scaleW : scaleH;
        nextW = Math.max(MIN_SIZE, orig.width * scale);
        nextH = Math.max(MIN_SIZE, orig.height * scale);
        if (nextW === MIN_SIZE) {
          nextH = Math.max(MIN_SIZE, nextW / orig.aspect);
        } else if (nextH === MIN_SIZE) {
          nextW = Math.max(MIN_SIZE, nextH * orig.aspect);
        }
      }

      localShiftX = ((nextW - orig.width) * 0.5) * signX;
      localShiftY = ((nextH - orig.height) * 0.5) * signY;
    } else {
      // Edge handles: free scaling along one axis
      if (state.kind === "resize-e") {
        nextW = Math.max(MIN_SIZE, orig.width + localDelta.x);
        localShiftX = (nextW - orig.width) * 0.5;
      } else if (state.kind === "resize-w") {
        nextW = Math.max(MIN_SIZE, orig.width - localDelta.x);
        localShiftX = -(nextW - orig.width) * 0.5;
      } else if (state.kind === "resize-s") {
        nextH = Math.max(MIN_SIZE, orig.height + localDelta.y);
        localShiftY = (nextH - orig.height) * 0.5;
      } else if (state.kind === "resize-n") {
        nextH = Math.max(MIN_SIZE, orig.height - localDelta.y);
        localShiftY = -(nextH - orig.height) * 0.5;
      }
    }

    // Optional snap to grid on edge/corner size
    if (snapSettings.snapToGrid && snapSettings.gridSize > 0) {
      const g = snapSettings.gridSize;
      const t = snapSettings.threshold;
      const nwSnap = Math.round(nextW / g) * g;
      const nhSnap = Math.round(nextH / g) * g;
      if (!isCorner) {
        if ((state.kind === "resize-e" || state.kind === "resize-w") && Math.abs(nextW - nwSnap) <= t && nwSnap >= MIN_SIZE) {
          const sign = state.kind === "resize-e" ? 1 : -1;
          nextW = nwSnap;
          localShiftX = ((nextW - orig.width) * 0.5) * sign;
        }
        if ((state.kind === "resize-s" || state.kind === "resize-n") && Math.abs(nextH - nhSnap) <= t && nhSnap >= MIN_SIZE) {
          const sign = state.kind === "resize-s" ? 1 : -1;
          nextH = nhSnap;
          localShiftY = ((nextH - orig.height) * 0.5) * sign;
        }
      }
    }

    const worldShift = rotateVec(localShiftX, localShiftY, orig.rotationDeg);
    const nextCx = orig.cx + worldShift.x;
    const nextCy = orig.cy + worldShift.y;
    const patch: TransformPatch = {
      x: nextCx - nextW * 0.5,
      y: nextCy - nextH * 0.5,
      width: nextW,
      height: nextH
    };
    state.latestPatch = patch;
    onLocalTransform(state.itemId, patch);
  };

  const handlePointerUp = (e: React.PointerEvent) => {
    const state = dragRef.current;
    if (state.kind === "none") return;
    try {
      (e.currentTarget as HTMLElement).releasePointerCapture(e.pointerId);
    } catch {
      // ignore if capture was already released
    }

    if (state.itemId && state.latestPatch) {
      onCommitTransform(state.itemId, state.latestPatch);
    }
    dragRef.current = {
      kind: "none",
      itemId: null,
      startClientX: 0,
      startClientY: 0,
      origPanX: pan.x,
      origPanY: pan.y
    };
    setGuides([]);
  };

  const handleDragOver = (e: React.DragEvent) => {
    e.preventDefault();
    setIsDraggingFile(true);
  };

  const handleDragLeave = () => {
    setIsDraggingFile(false);
  };

  const handleDrop = (e: React.DragEvent) => {
    e.preventDefault();
    setIsDraggingFile(false);
    onDropFiles(Array.from(e.dataTransfer.files));
  };

  const gridPixelSize = snapSettings.gridSize * zoom;
  const showGrid = snapSettings.snapToGrid && gridPixelSize >= 6;
  const sortedItems = [...items].sort((a, b) => a.zIndex - b.zIndex);

  return (
    <div
      ref={viewportRef}
      className={`canvas-viewport ${isDraggingFile ? "drag-over" : ""}`}
      onWheel={handleWheel}
      onPointerDown={(e) => beginDrag("pan", e)}
      onPointerMove={handlePointerMove}
      onPointerUp={handlePointerUp}
      onDragOver={handleDragOver}
      onDragLeave={handleDragLeave}
      onDrop={handleDrop}
    >
      {/* Dynamic grid background when snap-to-grid is active */}
      {showGrid && (
        <div
          className="canvas-grid-overlay"
          style={{
            backgroundSize: `${gridPixelSize}px ${gridPixelSize}px`,
            backgroundPosition: `${pan.x}px ${pan.y}px`
          }}
        />
      )}

      {/* World transform layer */}
      <div
        className="canvas-world"
        style={{
          transform: `translate(${pan.x}px, ${pan.y}px) scale(${zoom})`
        }}
      >
        {/* Workspace bounding box outline */}
        {bounds.hasContent && (
          <div
            className="workspace-bounds-frame"
            style={{
              left: bounds.minX,
              top: bounds.minY,
              width: bounds.maxX - bounds.minX,
              height: bounds.maxY - bounds.minY
            }}
          />
        )}

        {/* Images */}
        {sortedItems.map((item) => {
          if (!item.visible) return null;
          const isSelected = selectedIds.includes(item.id);
          return (
            <div
              key={item.id}
              className={`canvas-item ${isSelected ? "selected" : ""}`}
              style={{
                left: item.x,
                top: item.y,
                width: item.width,
                height: item.height,
                opacity: item.opacity,
                transform: `rotate(${item.rotationDeg}deg)`,
                zIndex: item.zIndex + 10
              }}
              onPointerDown={(e) => beginDrag("move", e, item)}
            >
              {item.previewDataUrl && (
                <img
                  src={item.previewDataUrl}
                  alt={item.name}
                  draggable={false}
                  className="canvas-item-img"
                />
              )}

              {isSelected && selectedIds.length > 1 && <div className="selection-overlay" />}
              {isSelected && selectedIds.length === 1 && (
                <div className="selection-overlay">
                  {/* Rotation stem and handle */}
                  <div className="rotate-stem" style={{ transform: `translateX(-50%) scale(${1 / zoom})` }}>
                    <div
                      className="rotate-handle"
                      title="拖动旋转（按住 Shift 以 15° 步进）"
                      onPointerDown={(e) => beginDrag("rotate", e, item)}
                    />
                  </div>

                  {/* Corner handles: proportional diagonal scaling */}
                  {(["nw", "ne", "sw", "se"] as const).map((corner) => (
                    <div
                      key={corner}
                      className={`resize-handle corner ${corner}`}
                      style={{ transform: `translate(-50%, -50%) scale(${1 / zoom})` }}
                      title="斜向拖动等比例缩放"
                      onPointerDown={(e) => beginDrag(`resize-${corner}`, e, item)}
                    />
                  ))}

                  {/* Edge handles: free scaling */}
                  {(["n", "e", "s", "w"] as const).map((edge) => (
                    <div
                      key={edge}
                      className={`resize-handle edge ${edge}`}
                      style={{ transform: `translate(-50%, -50%) scale(${1 / zoom})` }}
                      title="拖动自由缩放"
                      onPointerDown={(e) => beginDrag(`resize-${edge}`, e, item)}
                    />
                  ))}
                </div>
              )}
            </div>
          );
        })}

        {/* Alignment guide lines */}
        {guides.map((g, idx) =>
          g.orientation === "vertical" ? (
            <div
              key={`${idx}-v`}
              className={`guide-line vertical ${g.source}`}
              style={{
                left: g.position,
                top: g.start,
                height: Math.max(1, g.end - g.start),
                width: Math.max(1, 1.5 / zoom)
              }}
            />
          ) : (
            <div
              key={`${idx}-h`}
              className={`guide-line horizontal ${g.source}`}
              style={{
                top: g.position,
                left: g.start,
                width: Math.max(1, g.end - g.start),
                height: Math.max(1, 1.5 / zoom)
              }}
            />
          )
        )}
      </div>

      {/* Empty state */}
      {items.length === 0 && (
        <div className="canvas-empty-state" onPointerDown={(e) => e.stopPropagation()}>
          <div className="empty-icon">
            <ImagePlus size={36} strokeWidth={1.5} />
          </div>
          <p className="empty-title">拖入或粘贴图片开始编排</p>
          <p className="empty-subtitle">支持 PNG、JPEG、WebP、TIFF</p>
          <button type="button" className="btn btn-primary" onClick={onOpenFiles}>
            <ImagePlus size={15} />
            添加图片
          </button>
        </div>
      )}

      {/* Top-right snap toggle tabs */}
      <div className="canvas-snap-tabs" onPointerDown={(e) => e.stopPropagation()}>
        <button
          type="button"
          className={`snap-tab ${snapSettings.snapToGrid ? "active" : ""}`}
          onClick={onToggleSnapGrid}
          title="显示网格并自动吸附到网格"
        >
          <Grid3x3 size={14} />
          吸附网格
        </button>
        <button
          type="button"
          className={`snap-tab ${snapSettings.snapToImages ? "active" : ""}`}
          onClick={onToggleSnapImages}
          title="自动吸附到附近图片边缘和中心"
        >
          <Magnet size={14} />
          吸附图片
        </button>
      </div>

      {/* Bottom-left estimated workspace dimensions badge */}
      <div className="canvas-size-badge" onPointerDown={(e) => e.stopPropagation()}>
        <span className="badge-label">工作区预估尺寸</span>
        <span className="badge-value">
          {bounds.hasContent ? formatDimensions(bounds.estimatedWidth, bounds.estimatedHeight) : "—"}
        </span>
      </div>

      {/* Bottom-right zoom controls */}
      <div className="canvas-zoom-bar" onPointerDown={(e) => e.stopPropagation()}>
        <button
          type="button"
          className="zoom-btn"
          title="缩小"
          onClick={() => setZoom((z) => clamp(z * 0.85, 0.08, 6))}
        >
          <Minus size={14} />
        </button>
        <button type="button" className="zoom-value" title="重置缩放" onClick={fitView}>
          {Math.round(zoom * 100)}%
        </button>
        <button
          type="button"
          className="zoom-btn"
          title="放大"
          onClick={() => setZoom((z) => clamp(z * 1.15, 0.08, 6))}
        >
          <Plus size={14} />
        </button>
        <button type="button" className="zoom-btn" title="适应窗口" onClick={fitView}>
          <Maximize2 size={13} />
        </button>
      </div>
    </div>
  );
};
