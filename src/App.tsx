import React, { useCallback, useEffect, useState } from "react";
import { Download, FilePlus2, FolderOpen, Save, SaveAll, Trash } from "lucide-react";
import { api } from "./types";
import type {
  CanvasItemInfo,
  ExifData,
  ExportOptions,
  SnapSettings,
  TransformPatch,
  WorkspaceBounds
} from "./types";
import { CanvasView } from "./components/CanvasView";
import { InspectorPanel } from "./components/InspectorPanel";
import { ExifModal } from "./components/ExifModal";
import { ExportModal } from "./components/ExportModal";
import { formatBytes, formatDimensions } from "./utils/format";

const EMPTY_BOUNDS: WorkspaceBounds = {
  minX: 0,
  minY: 0,
  maxX: 0,
  maxY: 0,
  estimatedWidth: 0,
  estimatedHeight: 0,
  hasContent: false
};

const DEFAULT_SNAP: SnapSettings = {
  snapToGrid: true,
  snapToImages: true,
  gridSize: 32,
  threshold: 8
};

interface ToastMessage {
  kind: "info" | "success" | "error";
  text: string;
}

export const App: React.FC = () => {
  const [items, setItems] = useState<CanvasItemInfo[]>([]);
  const [bounds, setBounds] = useState<WorkspaceBounds>(EMPTY_BOUNDS);
  const [snapSettings, setSnapSettings] = useState<SnapSettings>(DEFAULT_SNAP);
  const [selectedIds, setSelectedIds] = useState<string[]>([]);
  const selectedId = selectedIds[0];
  const handleSelect = useCallback((id: string | null, toggle = false) => {
    if (id === null) {
      setSelectedIds([]);
    } else if (toggle) {
      setSelectedIds((prev) => prev.includes(id)
        ? prev.filter((selected) => selected !== id)
        : [...prev, id]);
    } else {
      setSelectedIds([id]);
    }
  }, []);
  const [dirty, setDirty] = useState(false);

  const [exportOpen, setExportOpen] = useState(false);
  const [exifOpen, setExifOpen] = useState(false);
  const [exifData, setExifData] = useState<ExifData | null>(null);
  const [exifItemId, setExifItemId] = useState<string | null>(null);
  const [toast, setToast] = useState<ToastMessage | null>(null);

  const showToast = useCallback((kind: ToastMessage["kind"], text: string) => {
    setToast({ kind, text });
  }, []);

  useEffect(() => {
    if (!toast) return;
    const timer = window.setTimeout(() => setToast(null), 3200);
    return () => window.clearTimeout(timer);
  }, [toast]);

  // Initial state sync from authoritative C++ core
  useEffect(() => {
    api
      .getSnapshot(true)
      .then((snap) => {
        setItems(snap.items);
        setBounds(snap.bounds);
        setSnapSettings(snap.snapSettings);
        setDirty(snap.dirty);
      })
      .catch((err) => {
        showToast("error", err instanceof Error ? err.message : "加载画布失败");
      });
  }, [showToast]);

  const handleImportFiles = useCallback(async (files?: File[]) => {
    try {
      if (files && !files.length) return;
      const res = files ? await api.addImageFiles(files) : await api.openImageFiles();
      if (!res) return;
      if (res.failed) showToast("error", `${res.failed} 个文件无法导入，请检查图片格式或文件是否损坏`);
      if (!res.items.length) return;
      setItems((prev) => [...prev, ...res.items]);
      setBounds(res.bounds);
      setDirty(true);
      setSelectedIds([res.items[res.items.length - 1].id]);
    } catch {
      showToast("error", "导入图片失败");
    }
  }, [showToast]);

  const handleOpenFiles = useCallback(() => handleImportFiles(), [handleImportFiles]);

  useEffect(() => {
    if (exportOpen || exifOpen) return;
    const handlePaste = (event: ClipboardEvent) => {
      if (event.defaultPrevented || !event.clipboardData) return;
      const target = event.target;
      if (target instanceof HTMLElement && (target.isContentEditable || target.closest("input, textarea, select"))) return;

      const files = Array.from(event.clipboardData.files).filter(
        (file) => file.type.startsWith("image/") || /\.(png|jpe?g|webp|tiff?)$/i.test(file.name)
      );
      if (!files.length) return;
      event.preventDefault();
      void handleImportFiles(files);
    };
    window.addEventListener("paste", handlePaste);
    return () => window.removeEventListener("paste", handlePaste);
  }, [exportOpen, exifOpen, handleImportFiles]);

  const handleLocalTransform = useCallback((id: string, patch: Partial<CanvasItemInfo>) => {
    setItems((prev) =>
      prev.map((item) => (item.id === id ? { ...item, ...patch } : item))
    );
  }, []);

  const handleCommitTransform = useCallback(
    async (id: string, patch: TransformPatch) => {
      try {
        const res = await api.updateItemTransform(id, patch);
        setItems((prev) =>
          prev.map((item) =>
            item.id === id ? { ...item, ...res.item, previewDataUrl: item.previewDataUrl } : item
          )
        );
        setBounds(res.bounds);
        setDirty(true);
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "更新变换失败");
      }
    },
    [showToast]
  );

  const handleResetOriginalSize = useCallback(
    async (id: string) => {
      try {
        const res = await api.resetItemSize(id);
        setItems((prev) =>
          prev.map((item) =>
            item.id === id ? { ...item, ...res.item, previewDataUrl: item.previewDataUrl } : item
          )
        );
        setBounds(res.bounds);
        setDirty(true);
        showToast("success", "已还原为原始尺寸");
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "还原原始尺寸失败");
      }
    },
    [showToast]
  );

  const handleReorder = useCallback(
    async (id: string, direction: "front" | "back" | "forward" | "backward") => {
      try {
        const snap = await api.reorderItem(id, direction);
        setItems((prev) => {
          const previewMap = new Map(prev.map((p) => [p.id, p.previewDataUrl]));
          return snap.items.map((item) => ({
            ...item,
            previewDataUrl: previewMap.get(item.id)
          }));
        });
        setBounds(snap.bounds);
        setDirty(snap.dirty);
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "调整图层顺序失败");
      }
    },
    [showToast]
  );

  const handleRemove = useCallback(
    async (id: string) => {
      try {
        const nextBounds = await api.removeItem(id);
        setItems((prev) => prev.filter((item) => item.id !== id));
        setBounds(nextBounds);
        setSelectedIds((prev) => prev.filter((selected) => selected !== id));
        setDirty(true);
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "移除图片失败");
      }
    },
    [showToast]
  );

  const handleClear = useCallback(async () => {
    try {
      const snap = await api.clearItems();
      setItems([]);
      setBounds(snap.bounds);
      setSelectedIds([]);
      setDirty(false);
    } catch (err) {
      showToast("error", err instanceof Error ? err.message : "清空画布失败");
    }
  }, [showToast]);

  const handleToggleSnapGrid = useCallback(async () => {
    const next = await api.updateSnapSettings({ snapToGrid: !snapSettings.snapToGrid });
    setSnapSettings(next);
  }, [snapSettings.snapToGrid]);

  const handleToggleSnapImages = useCallback(async () => {
    const next = await api.updateSnapSettings({ snapToImages: !snapSettings.snapToImages });
    setSnapSettings(next);
  }, [snapSettings.snapToImages]);

  const handleViewExif = useCallback(
    async (id: string) => {
      try {
        const data = await api.getItemExif(id);
        setExifItemId(id);
        setExifData(data);
        setExifOpen(true);
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "读取 EXIF 失败");
      }
    },
    [showToast]
  );

  const handleStripExif = useCallback(
    async (id: string, persistToDisk = true) => {
      try {
        const updated = await api.stripItemExif(id, persistToDisk);
        setItems((prev) =>
          prev.map((item) =>
            item.id === id ? { ...item, ...updated, previewDataUrl: item.previewDataUrl } : item
          )
        );
        if (exifItemId === id) {
          setExifData({ hasExif: false, format: updated.format, entries: [] });
        }
        showToast("success", "已清除 EXIF 元数据");
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "清除 EXIF 失败");
      }
    },
    [exifItemId, showToast]
  );

  const handleSave = useCallback(
    async (saveAs: boolean) => {
      if (items.length === 0) return;
      try {
        const res = await api.saveCanvas({ saveAs });
        if (!res) return;
        setDirty(false);
        showToast(
          "success",
          `已保存 (${formatDimensions(res.width, res.height)} · ${formatBytes(res.bytesWritten)})`
        );
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "保存失败");
      }
    },
    [items.length, showToast]
  );

  const handleExport = useCallback(
    async (options: ExportOptions) => {
      try {
        const res = await api.exportCanvas(options);
        if (!res) return;
        setExportOpen(false);
        showToast(
          "success",
          `导出完成 (${formatDimensions(res.width, res.height)} · ${formatBytes(res.bytesWritten)})`
        );
      } catch (err) {
        showToast("error", err instanceof Error ? err.message : "导出失败");
      }
    },
    [showToast]
  );

  // Keyboard shortcuts
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      if (target && (target.tagName === "INPUT" || target.tagName === "TEXTAREA")) {
        return;
      }
      if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "s") {
        e.preventDefault();
        handleSave(e.shiftKey);
      } else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "o") {
        e.preventDefault();
        handleOpenFiles();
      } else if ((e.key === "Delete" || e.key === "Backspace") && selectedIds.length === 1) {
        e.preventDefault();
        handleRemove(selectedId);
      }
    };
    window.addEventListener("keydown", onKeyDown);
    return () => window.removeEventListener("keydown", onKeyDown);
  }, [handleOpenFiles, handleRemove, handleSave, selectedId, selectedIds.length]);

  const selectedItem = items.find((item) => item.id === selectedId) ?? null;
  const exifItem = items.find((item) => item.id === exifItemId) ?? null;

  return (
    <div className="app-shell">
      {/* Top toolbar */}
      <header className="top-toolbar">
        <div className="toolbar-left">
          <div className="app-title">
            <FilePlus2 size={16} />
            <span>Image manipulate</span>
            {dirty && <span className="dirty-dot" title="有未保存的更改" />}
          </div>
        </div>

        <div className="toolbar-actions">
          <button type="button" className="btn btn-secondary" onClick={handleOpenFiles}>
            <FolderOpen size={14} />
            添加图片
          </button>
          <button
            type="button"
            className="btn btn-secondary"
            disabled={items.length === 0}
            onClick={() => handleSave(false)}
          >
            <Save size={14} />
            保存
          </button>
          <button
            type="button"
            className="btn btn-secondary"
            disabled={items.length === 0}
            onClick={() => handleSave(true)}
          >
            <SaveAll size={14} />
            另存为
          </button>
          <button
            type="button"
            className="btn btn-primary"
            disabled={!bounds.hasContent}
            onClick={() => setExportOpen(true)}
          >
            <Download size={14} />
            导出
          </button>
          {items.length > 0 && (
            <button
              type="button"
              className="icon-btn"
              title="清空画布"
              onClick={handleClear}
            >
              <Trash size={14} />
            </button>
          )}
        </div>
      </header>

      {/* Workspace main split */}
      <main className="workspace-body">
        <CanvasView
          items={items}
          bounds={bounds}
          selectedIds={selectedIds}
          snapSettings={snapSettings}
          onSelect={handleSelect}
          onLocalTransform={handleLocalTransform}
          onCommitTransform={handleCommitTransform}
          onToggleSnapGrid={handleToggleSnapGrid}
          onToggleSnapImages={handleToggleSnapImages}
          onOpenFiles={handleOpenFiles}
          onDropFiles={handleImportFiles}
        />

        <InspectorPanel
          items={items}
          selectedItem={selectedItem}
          selectedIds={selectedIds}
          onSelect={handleSelect}
          onUpdateTransform={handleCommitTransform}
          onResetOriginalSize={handleResetOriginalSize}
          onReorder={handleReorder}
          onRemove={handleRemove}
          onViewExif={handleViewExif}
          onStripExif={handleStripExif}
        />
      </main>

      <ExifModal
        open={exifOpen}
        itemName={exifItem?.name ?? ""}
        exif={exifData}
        onClose={() => setExifOpen(false)}
        onStrip={() => {
          if (exifItemId) handleStripExif(exifItemId, true);
        }}
      />

      <ExportModal
        open={exportOpen}
        bounds={bounds}
        onClose={() => setExportOpen(false)}
        onExport={handleExport}
      />

      {toast && <div className={`toast ${toast.kind}`}>{toast.text}</div>}
    </div>
  );
};
