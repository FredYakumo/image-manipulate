import React from "react";
import {
  ArrowDown,
  ArrowUp,
  Eye,
  EyeOff,
  FileSearch,
  Maximize,
  RotateCcw,
  RotateCw,
  ShieldOff,
  Trash2
} from "lucide-react";
import type { CanvasItemInfo, TransformPatch } from "../types";
import { matchMaximumSize } from "../utils/geometry";
import { formatDimensions } from "../utils/format";

interface InspectorPanelProps {
  items: CanvasItemInfo[];
  selectedItem: CanvasItemInfo | null;
  selectedIds: string[];
  onSelect: (id: string, toggle?: boolean) => void;
  onUpdateTransform: (id: string, patch: TransformPatch) => void;
  onResetOriginalSize: (id: string) => void;
  onReorder: (id: string, direction: "front" | "back" | "forward" | "backward") => void;
  onRemove: (id: string) => void;
  onViewExif: (id: string) => void;
  onStripExif: (id: string, persistToDisk: boolean) => void;
}

export const InspectorPanel: React.FC<InspectorPanelProps> = ({
  items,
  selectedItem,
  selectedIds,
  onSelect,
  onUpdateTransform,
  onResetOriginalSize,
  onReorder,
  onRemove,
  onViewExif,
  onStripExif
}) => {
  const selection = new Set(selectedIds);
  const orderedLayers = [...items].sort((a, b) => b.zIndex - a.zIndex);

  const matchProperty = (
    field: "x" | "y" | "width" | "height",
    basis: "first" | "min" | "max"
  ) => {
    if (!selectedItem) return;
    const selected = items.filter((item) => selection.has(item.id));
    const value = basis === "first"
      ? selectedItem[field]
      : Math[basis](...selected.map((item) => item[field]));

    for (const item of selected) {
      if (item[field] !== value) onUpdateTransform(item.id, { [field]: value });
    }
  };

  const handleMatchMaximum = (field: "width" | "height") => {
    const selected = items.filter((item) => selection.has(item.id));
    for (const { id, patch } of matchMaximumSize(selected, field)) {
      onUpdateTransform(id, patch);
    }
  };

  const handleNumberChange = (field: keyof TransformPatch, raw: string) => {
    if (!selectedItem) return;
    const value = Number(raw);
    if (!Number.isFinite(value)) return;
    onUpdateTransform(selectedItem.id, { [field]: value });
  };

  return (
    <aside className="inspector-panel">
      {/* Layers list */}
      <section className="panel-section layers-section">
        <div className="section-header">
          <span>图层</span>
          <span className="section-count">{items.length}</span>
        </div>
        <div className="layers-list">
          {orderedLayers.length === 0 ? (
            <div className="panel-empty">暂无图片</div>
          ) : (
            orderedLayers.map((item) => {
              const active = selection.has(item.id);
              return (
                <div
                  key={item.id}
                  className={`layer-row ${active ? "active" : ""}`}
                  onClick={(e) => onSelect(item.id, e.shiftKey)}
                >
                  <div className="layer-thumb">
                    {item.previewDataUrl && <img src={item.previewDataUrl} alt="" />}
                  </div>
                  <div className="layer-meta">
                    <div className="layer-name" title={item.name}>
                      {item.name}
                    </div>
                    <div className="layer-dim">
                      {formatDimensions(item.width, item.height)}
                    </div>
                  </div>
                  <button
                    type="button"
                    className="icon-btn"
                    title={item.visible ? "隐藏" : "显示"}
                    onClick={(e) => {
                      e.stopPropagation();
                      onUpdateTransform(item.id, { visible: !item.visible });
                    }}
                  >
                    {item.visible ? <Eye size={13} /> : <EyeOff size={13} />}
                  </button>
                </div>
              );
            })
          )}
        </div>
      </section>

      {/* Selected item properties */}
      {selectedItem && selectedIds.length > 1 ? (
        <section className="panel-section">
          <div className="section-header">
            <span>位置与尺寸</span>
            <span className="section-count">已选 {selectedIds.length} 张</span>
          </div>
          <div className="match-grid">
            {(["x", "y", "width", "height"] as const).map((field) => (
              <React.Fragment key={field}>
                {(["first", "min", "max"] as const).map((basis) => (
                  <button
                    key={basis}
                    type="button"
                    className="btn btn-secondary"
                    aria-label={`same ${field} (${basis})`}
                    title={basis === "first" ? selectedItem.name : `same ${field} (${basis})`}
                    onClick={() => matchProperty(field, basis)}
                  >
                    {basis === "first" ? `same ${field}` : basis}
                  </button>
                ))}
              </React.Fragment>
            ))}
            {(["height", "width"] as const).map((field) => (
              <button
                key={`proportional-${field}`}
                type="button"
                className="btn btn-secondary match-proportional"
                title={field === "height" ? "等比缩放，向右推开重叠图片" : "等比缩放，向下推开重叠图片"}
                onClick={() => handleMatchMaximum(field)}
              >
                Match maximum {field} (keep ratios)
              </button>
            ))}
          </div>
          <div className="prop-hint layer-name" title={selectedItem.name}>
            基准图片：{selectedItem.name}
          </div>
        </section>
      ) : selectedItem ? (
        <>
          <section className="panel-section">
            <div className="section-header">
              <span>位置与尺寸</span>
              <button
                type="button"
                className="text-action"
                onClick={() => onResetOriginalSize(selectedItem.id)}
                title="还原图片原始尺寸"
              >
                <Maximize size={12} />
                还原原始尺寸
              </button>
            </div>

            <div className="prop-grid">
              <label className="prop-field">
                <span>X</span>
                <input
                  type="number"
                  value={Math.round(selectedItem.x)}
                  onChange={(e) => handleNumberChange("x", e.target.value)}
                />
              </label>
              <label className="prop-field">
                <span>Y</span>
                <input
                  type="number"
                  value={Math.round(selectedItem.y)}
                  onChange={(e) => handleNumberChange("y", e.target.value)}
                />
              </label>
              <label className="prop-field">
                <span>宽</span>
                <input
                  type="number"
                  min={16}
                  value={Math.round(selectedItem.width)}
                  onChange={(e) => handleNumberChange("width", e.target.value)}
                />
              </label>
              <label className="prop-field">
                <span>高</span>
                <input
                  type="number"
                  min={16}
                  value={Math.round(selectedItem.height)}
                  onChange={(e) => handleNumberChange("height", e.target.value)}
                />
              </label>
            </div>

            <div className="prop-hint">
              原始尺寸：{formatDimensions(selectedItem.naturalWidth, selectedItem.naturalHeight)}
            </div>
          </section>

          <section className="panel-section">
            <div className="section-header">
              <span>旋转与不透明度</span>
            </div>

            <div className="rotate-row">
              <label className="prop-field flex-1">
                <span>角度 (°)</span>
                <input
                  type="number"
                  step={1}
                  value={Math.round(selectedItem.rotationDeg * 10) / 10}
                  onChange={(e) => handleNumberChange("rotationDeg", e.target.value)}
                />
              </label>
              <button
                type="button"
                className="btn-chip"
                title="逆时针旋转 90°"
                onClick={() =>
                  onUpdateTransform(selectedItem.id, {
                    rotationDeg: selectedItem.rotationDeg - 90
                  })
                }
              >
                <RotateCcw size={13} />
              </button>
              <button
                type="button"
                className="btn-chip"
                title="顺时针旋转 90°"
                onClick={() =>
                  onUpdateTransform(selectedItem.id, {
                    rotationDeg: selectedItem.rotationDeg + 90
                  })
                }
              >
                <RotateCw size={13} />
              </button>
              <button
                type="button"
                className="btn-chip"
                title="归零"
                onClick={() => onUpdateTransform(selectedItem.id, { rotationDeg: 0 })}
              >
                0°
              </button>
            </div>

            <div className="slider-field">
              <div className="slider-header">
                <span>不透明度</span>
                <span>{Math.round(selectedItem.opacity * 100)}%</span>
              </div>
              <input
                type="range"
                min={0}
                max={100}
                value={Math.round(selectedItem.opacity * 100)}
                onChange={(e) =>
                  onUpdateTransform(selectedItem.id, {
                    opacity: Number(e.target.value) / 100
                  })
                }
              />
            </div>

            <div className="action-row">
              <button
                type="button"
                className="btn btn-secondary btn-sm flex-1"
                onClick={() => onReorder(selectedItem.id, "forward")}
              >
                <ArrowUp size={13} />
                上移一层
              </button>
              <button
                type="button"
                className="btn btn-secondary btn-sm flex-1"
                onClick={() => onReorder(selectedItem.id, "backward")}
              >
                <ArrowDown size={13} />
                下移一层
              </button>
            </div>
          </section>

          <section className="panel-section">
            <div className="section-header">
              <span>EXIF 信息</span>
              <span className={`status-pill ${selectedItem.hasExif ? "has" : "none"}`}>
                {selectedItem.exifStripped
                  ? "已清除"
                  : selectedItem.hasExif
                    ? "包含 EXIF"
                    : "无 EXIF"}
              </span>
            </div>
            <div className="action-row">
              <button
                type="button"
                className="btn btn-secondary btn-sm flex-1"
                onClick={() => onViewExif(selectedItem.id)}
              >
                <FileSearch size={13} />
                查看 EXIF
              </button>
              <button
                type="button"
                className="btn btn-danger-ghost btn-sm flex-1"
                onClick={() => onStripExif(selectedItem.id, true)}
                disabled={!selectedItem.hasExif && selectedItem.exifStripped}
                title="从当前图片及原文件中清除 EXIF 元数据"
              >
                <ShieldOff size={13} />
                清除 EXIF
              </button>
            </div>
          </section>

          <section className="panel-section footer-section">
            <button
              type="button"
              className="btn btn-danger-ghost w-full"
              onClick={() => onRemove(selectedItem.id)}
            >
              <Trash2 size={14} />
              从画布移除
            </button>
          </section>
        </>
      ) : (
        <section className="panel-section">
          <div className="panel-empty">选择画布上的图片以调整属性</div>
        </section>
      )}
    </aside>
  );
};
