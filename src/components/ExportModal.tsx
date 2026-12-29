import React, { useState } from "react";
import { Download, X } from "lucide-react";
import type { ExportOptions, WorkspaceBounds } from "../types";
import { formatDimensions, hexToRgba } from "../utils/format";

interface ExportModalProps {
  open: boolean;
  bounds: WorkspaceBounds;
  onClose: () => void;
  onExport: (options: ExportOptions) => void;
}

export const ExportModal: React.FC<ExportModalProps> = ({
  open,
  bounds,
  onClose,
  onExport
}) => {
  const [format, setFormat] = useState<"png" | "jpeg" | "webp">("png");
  const [scale, setScale] = useState(1);
  const [quality, setQuality] = useState(92);
  const [transparent, setTransparent] = useState(true);
  const [bgHex, setBgHex] = useState("#ffffff");

  if (!open) return null;

  const outWidth = Math.max(1, Math.round(bounds.estimatedWidth * scale));
  const outHeight = Math.max(1, Math.round(bounds.estimatedHeight * scale));
  const allowTransparency = format !== "jpeg";

  const handleSubmit = () => {
    onExport({
      format,
      scale,
      quality,
      transparentBackground: allowTransparency && transparent,
      background: hexToRgba(bgHex, 255)
    });
  };

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="modal-card export-modal" onClick={(e) => e.stopPropagation()}>
        <div className="modal-header">
          <div>
            <h3 className="modal-title">导出图片</h3>
            <p className="modal-subtitle">按原始比例输出当前工作区</p>
          </div>
          <button type="button" className="icon-btn" onClick={onClose} aria-label="关闭">
            <X size={16} />
          </button>
        </div>

        <div className="modal-body">
          <div className="export-preview-size">
            <span>导出尺寸</span>
            <strong>{formatDimensions(outWidth, outHeight)}</strong>
          </div>

          <div className="form-row">
            <span className="form-label">格式</span>
            <div className="segmented-control">
              {(["png", "jpeg", "webp"] as const).map((fmt) => (
                <button
                  key={fmt}
                  type="button"
                  className={`seg-btn ${format === fmt ? "active" : ""}`}
                  onClick={() => setFormat(fmt)}
                >
                  {fmt.toUpperCase()}
                </button>
              ))}
            </div>
          </div>

          <div className="form-row">
            <span className="form-label">倍率</span>
            <div className="segmented-control">
              {[0.5, 1, 2].map((s) => (
                <button
                  key={s}
                  type="button"
                  className={`seg-btn ${scale === s ? "active" : ""}`}
                  onClick={() => setScale(s)}
                >
                  {s}×
                </button>
              ))}
            </div>
          </div>

          {format !== "png" && (
            <div className="slider-field">
              <div className="slider-header">
                <span>压缩质量</span>
                <span>{quality}%</span>
              </div>
              <input
                type="range"
                min={10}
                max={100}
                value={quality}
                onChange={(e) => setQuality(Number(e.target.value))}
              />
            </div>
          )}

          <div className="form-row">
            <span className="form-label">背景</span>
            <div className="bg-options">
              {allowTransparency && (
                <label className="checkbox-label">
                  <input
                    type="checkbox"
                    checked={transparent}
                    onChange={(e) => setTransparent(e.target.checked)}
                  />
                  透明背景
                </label>
              )}
              {(!allowTransparency || !transparent) && (
                <input
                  type="color"
                  value={bgHex}
                  onChange={(e) => setBgHex(e.target.value)}
                  className="color-picker"
                  title="选择背景颜色"
                />
              )}
            </div>
          </div>
        </div>

        <div className="modal-footer">
          <button type="button" className="btn btn-secondary" onClick={onClose}>
            取消
          </button>
          <button type="button" className="btn btn-primary" onClick={handleSubmit}>
            <Download size={14} />
            导出
          </button>
        </div>
      </div>
    </div>
  );
};
