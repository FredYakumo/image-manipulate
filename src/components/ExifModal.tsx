import React from "react";
import { ShieldOff, X } from "lucide-react";
import type { ExifData } from "../types";

interface ExifModalProps {
  open: boolean;
  itemName: string;
  exif: ExifData | null;
  onClose: () => void;
  onStrip: () => void;
}

export const ExifModal: React.FC<ExifModalProps> = ({
  open,
  itemName,
  exif,
  onClose,
  onStrip
}) => {
  if (!open) return null;

  const entries = exif?.entries ?? [];

  return (
    <div className="modal-backdrop" onClick={onClose}>
      <div className="modal-card exif-modal" onClick={(e) => e.stopPropagation()}>
        <div className="modal-header">
          <div>
            <h3 className="modal-title">EXIF 信息</h3>
            <p className="modal-subtitle">{itemName}</p>
          </div>
          <button type="button" className="icon-btn" onClick={onClose} aria-label="关闭">
            <X size={16} />
          </button>
        </div>

        <div className="modal-body exif-body">
          {entries.length === 0 ? (
            <div className="modal-empty">未检测到 EXIF 元数据</div>
          ) : (
            <table className="exif-table">
              <thead>
                <tr>
                  <th>分组</th>
                  <th>项目</th>
                  <th>值</th>
                </tr>
              </thead>
              <tbody>
                {entries.map((entry, idx) => (
                  <tr key={`${entry.group}-${entry.key}-${idx}`}>
                    <td className="exif-group">{entry.group}</td>
                    <td className="exif-label">{entry.label}</td>
                    <td className="exif-value">{entry.value}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          )}
        </div>

        <div className="modal-footer">
          <button
            type="button"
            className="btn btn-danger-ghost"
            onClick={onStrip}
            disabled={!exif?.hasExif && entries.length === 0}
          >
            <ShieldOff size={14} />
            清除 EXIF
          </button>
          <button type="button" className="btn btn-primary" onClick={onClose}>
            完成
          </button>
        </div>
      </div>
    </div>
  );
};
