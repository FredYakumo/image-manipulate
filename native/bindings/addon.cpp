#include "canvas/canvas_engine.h"

#include <napi.h>

#include <memory>
#include <string>

namespace {

    using namespace imgarr::canvas;
    using namespace imgarr::image;

    CanvasEngine &get_engine() {
        static CanvasEngine engine;
        return engine;
    }

    Napi::Object make_error_object(Napi::Env env, const std::string &code, const std::string &message) {
        Napi::Error err = Napi::Error::New(env, message);
        Napi::Object obj = err.Value();
        obj.Set("code", Napi::String::New(env, code));
        return obj;
    }

    Napi::Object item_to_js(Napi::Env env, const CanvasItemInfo &info) {
        Napi::Object obj = Napi::Object::New(env);
        obj.Set("id", Napi::String::New(env, info.id));
        obj.Set("name", Napi::String::New(env, info.name));
        obj.Set("filePath", Napi::String::New(env, info.file_path));
        obj.Set("format", Napi::String::New(env, info.format));
        obj.Set("naturalWidth", Napi::Number::New(env, info.natural_width));
        obj.Set("naturalHeight", Napi::Number::New(env, info.natural_height));
        obj.Set("x", Napi::Number::New(env, info.x));
        obj.Set("y", Napi::Number::New(env, info.y));
        obj.Set("width", Napi::Number::New(env, info.width));
        obj.Set("height", Napi::Number::New(env, info.height));
        obj.Set("rotationDeg", Napi::Number::New(env, info.rotation_deg));
        obj.Set("opacity", Napi::Number::New(env, info.opacity));
        obj.Set("zIndex", Napi::Number::New(env, info.z_index));
        obj.Set("hasExif", Napi::Boolean::New(env, info.has_exif));
        obj.Set("exifStripped", Napi::Boolean::New(env, info.exif_stripped));
        obj.Set("visible", Napi::Boolean::New(env, info.visible));
        if (!info.preview_data_url.empty()) {
            obj.Set("previewDataUrl", Napi::String::New(env, info.preview_data_url));
        }
        return obj;
    }

    Napi::Object bounds_to_js(Napi::Env env, const WorkspaceBounds &bounds) {
        Napi::Object obj = Napi::Object::New(env);
        obj.Set("minX", Napi::Number::New(env, bounds.min_x));
        obj.Set("minY", Napi::Number::New(env, bounds.min_y));
        obj.Set("maxX", Napi::Number::New(env, bounds.max_x));
        obj.Set("maxY", Napi::Number::New(env, bounds.max_y));
        obj.Set("estimatedWidth", Napi::Number::New(env, bounds.estimated_width));
        obj.Set("estimatedHeight", Napi::Number::New(env, bounds.estimated_height));
        obj.Set("hasContent", Napi::Boolean::New(env, bounds.has_content));
        return obj;
    }

    Napi::Object snap_settings_to_js(Napi::Env env, const SnapSettings &s) {
        Napi::Object obj = Napi::Object::New(env);
        obj.Set("snapToGrid", Napi::Boolean::New(env, s.snap_to_grid));
        obj.Set("snapToImages", Napi::Boolean::New(env, s.snap_to_images));
        obj.Set("gridSize", Napi::Number::New(env, s.grid_size));
        obj.Set("threshold", Napi::Number::New(env, s.threshold));
        return obj;
    }

    Napi::Object snapshot_to_js(Napi::Env env, const CanvasSnapshot &snap) {
        Napi::Object obj = Napi::Object::New(env);
        Napi::Array arr = Napi::Array::New(env, snap.items.size());
        for (std::size_t i = 0; i < snap.items.size(); ++i) {
            arr.Set(static_cast<std::uint32_t>(i), item_to_js(env, snap.items[i]));
        }
        obj.Set("items", arr);
        obj.Set("bounds", bounds_to_js(env, snap.bounds));
        obj.Set("snapSettings", snap_settings_to_js(env, snap.snap_settings));
        obj.Set("dirty", Napi::Boolean::New(env, snap.dirty));
        return obj;
    }

    Napi::Object exif_to_js(Napi::Env env, const ExifData &exif) {
        Napi::Object obj = Napi::Object::New(env);
        obj.Set("hasExif", Napi::Boolean::New(env, exif.has_exif));
        obj.Set("format", Napi::String::New(env, exif.format));
        Napi::Array entries = Napi::Array::New(env, exif.entries.size());
        for (std::size_t i = 0; i < exif.entries.size(); ++i) {
            Napi::Object e = Napi::Object::New(env);
            e.Set("group", Napi::String::New(env, exif.entries[i].group));
            e.Set("tagId", Napi::Number::New(env, exif.entries[i].tag_id));
            e.Set("key", Napi::String::New(env, exif.entries[i].key));
            e.Set("label", Napi::String::New(env, exif.entries[i].label));
            e.Set("value", Napi::String::New(env, exif.entries[i].value));
            entries.Set(static_cast<std::uint32_t>(i), e);
        }
        obj.Set("entries", entries);
        return obj;
    }

    Napi::Object export_result_to_js(Napi::Env env, const ExportResult &res) {
        Napi::Object obj = Napi::Object::New(env);
        obj.Set("outputPath", Napi::String::New(env, res.output_path));
        obj.Set("width", Napi::Number::New(env, res.width));
        obj.Set("height", Napi::Number::New(env, res.height));
        obj.Set("bytesWritten", Napi::Number::New(env, static_cast<double>(res.bytes_written)));
        obj.Set("format", Napi::String::New(env, res.format));
        return obj;
    }

    ColorRgba parse_color_arg(const Napi::Object &obj, const char *key, ColorRgba fallback) {
        if (!obj.Has(key) || !obj.Get(key).IsObject()) {
            return fallback;
        }
        Napi::Object c = obj.Get(key).As<Napi::Object>();
        auto get_u8 = [&](const char *ch, std::uint8_t def) -> std::uint8_t {
            if (!c.Has(ch) || !c.Get(ch).IsNumber()) {
                return def;
            }
            const int v = c.Get(ch).As<Napi::Number>().Int32Value();
            return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
        };
        return ColorRgba{get_u8("r", fallback.r), get_u8("g", fallback.g), get_u8("b", fallback.b),
                         get_u8("a", fallback.a)};
    }

    // --- Async workers for heavy I/O and image processing ---

    class AddImageWorker : public Napi::AsyncWorker {
      public:
        AddImageWorker(Napi::Env env, std::string path, Napi::Promise::Deferred deferred)
            : Napi::AsyncWorker(env), path_(std::move(path)), deferred_(std::move(deferred)) {}

        void Execute() override {
            result_ = get_engine().add_image_file(path_);
        }

        void OnOK() override {
            Napi::Env env = Env();
            if (!result_.ok || !result_.value_opt.has_value()) {
                deferred_.Reject(make_error_object(env, result_.error_code, result_.error_message));
                return;
            }
            Napi::Object payload = Napi::Object::New(env);
            payload.Set("item", item_to_js(env, *result_.value_opt));
            payload.Set("bounds", bounds_to_js(env, get_engine().get_workspace_bounds()));
            deferred_.Resolve(payload);
        }

        void OnError(const Napi::Error &e) override {
            deferred_.Reject(e.Value());
        }

      private:
        std::string path_;
        Napi::Promise::Deferred deferred_;
        Result<CanvasItemInfo> result_;
    };

    class StripExifWorker : public Napi::AsyncWorker {
      public:
        StripExifWorker(Napi::Env env, std::string item_id, bool persist, Napi::Promise::Deferred deferred)
            : Napi::AsyncWorker(env), item_id_(std::move(item_id)), persist_(persist), deferred_(std::move(deferred)) {}

        void Execute() override {
            result_ = get_engine().strip_item_exif(item_id_, persist_);
        }

        void OnOK() override {
            Napi::Env env = Env();
            if (!result_.ok || !result_.value_opt.has_value()) {
                deferred_.Reject(make_error_object(env, result_.error_code, result_.error_message));
                return;
            }
            deferred_.Resolve(item_to_js(env, *result_.value_opt));
        }

        void OnError(const Napi::Error &e) override {
            deferred_.Reject(e.Value());
        }

      private:
        std::string item_id_;
        bool persist_;
        Napi::Promise::Deferred deferred_;
        Result<CanvasItemInfo> result_;
    };

    class ExportCanvasWorker : public Napi::AsyncWorker {
      public:
        ExportCanvasWorker(Napi::Env env, ExportOptions options, Napi::Promise::Deferred deferred)
            : Napi::AsyncWorker(env), options_(std::move(options)), deferred_(std::move(deferred)) {}

        void Execute() override {
            result_ = get_engine().export_canvas(options_);
        }

        void OnOK() override {
            Napi::Env env = Env();
            if (!result_.ok || !result_.value_opt.has_value()) {
                deferred_.Reject(make_error_object(env, result_.error_code, result_.error_message));
                return;
            }
            deferred_.Resolve(export_result_to_js(env, *result_.value_opt));
        }

        void OnError(const Napi::Error &e) override {
            deferred_.Reject(e.Value());
        }

      private:
        ExportOptions options_;
        Napi::Promise::Deferred deferred_;
        Result<ExportResult> result_;
    };

    class SaveCanvasWorker : public Napi::AsyncWorker {
      public:
        SaveCanvasWorker(Napi::Env env, std::string path_override, int quality, bool transparent, ColorRgba bg,
                         Napi::Promise::Deferred deferred)
            : Napi::AsyncWorker(env), path_override_(std::move(path_override)), quality_(quality),
              transparent_(transparent), bg_(bg), deferred_(std::move(deferred)) {}

        void Execute() override {
            result_ = get_engine().save_canvas(path_override_, quality_, transparent_, bg_);
        }

        void OnOK() override {
            Napi::Env env = Env();
            if (!result_.ok || !result_.value_opt.has_value()) {
                deferred_.Reject(make_error_object(env, result_.error_code, result_.error_message));
                return;
            }
            deferred_.Resolve(export_result_to_js(env, *result_.value_opt));
        }

        void OnError(const Napi::Error &e) override {
            deferred_.Reject(e.Value());
        }

      private:
        std::string path_override_;
        int quality_;
        bool transparent_;
        ColorRgba bg_;
        Napi::Promise::Deferred deferred_;
        Result<ExportResult> result_;
    };

    // --- Exported Node-API functions ---

    Napi::Value add_image_file_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        auto deferred = Napi::Promise::Deferred::New(env);
        if (info.Length() < 1 || !info[0].IsString()) {
            deferred.Reject(make_error_object(env, "INVALID_ARGUMENT", "必须提供图片文件路径"));
            return deferred.Promise();
        }
        auto *worker = new AddImageWorker(env, info[0].As<Napi::String>().Utf8Value(), deferred);
        worker->Queue();
        return deferred.Promise();
    }

    Napi::Value remove_item_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 1 || !info[0].IsString()) {
            Napi::TypeError::New(env, "必须提供图片 ID").ThrowAsJavaScriptException();
            return env.Null();
        }
        try {
            auto res = get_engine().remove_item(info[0].As<Napi::String>().Utf8Value());
            if (!res.ok) {
                Napi::Error::New(env, res.error_message).ThrowAsJavaScriptException();
                return env.Null();
            }
            return bounds_to_js(env, get_engine().get_workspace_bounds());
        } catch (const std::exception &ex) {
            Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
            return env.Null();
        }
    }

    Napi::Value clear_items_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        get_engine().clear_items();
        return snapshot_to_js(env, get_engine().get_snapshot(false));
    }

    Napi::Value update_item_transform_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 2 || !info[0].IsString() || !info[1].IsObject()) {
            Napi::TypeError::New(env, "参数无效").ThrowAsJavaScriptException();
            return env.Null();
        }
        try {
            const std::string item_id = info[0].As<Napi::String>().Utf8Value();
            Napi::Object obj = info[1].As<Napi::Object>();
            ItemTransformUpdate upd;
            if (obj.Has("x") && obj.Get("x").IsNumber()) {
                upd.x_opt = obj.Get("x").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("y") && obj.Get("y").IsNumber()) {
                upd.y_opt = obj.Get("y").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("width") && obj.Get("width").IsNumber()) {
                upd.width_opt = obj.Get("width").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("height") && obj.Get("height").IsNumber()) {
                upd.height_opt = obj.Get("height").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("rotationDeg") && obj.Get("rotationDeg").IsNumber()) {
                upd.rotation_deg_opt = obj.Get("rotationDeg").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("opacity") && obj.Get("opacity").IsNumber()) {
                upd.opacity_opt = obj.Get("opacity").As<Napi::Number>().DoubleValue();
            }
            if (obj.Has("visible") && obj.Get("visible").IsBoolean()) {
                upd.visible_opt = obj.Get("visible").As<Napi::Boolean>().Value();
            }

            auto res = get_engine().update_item_transform(item_id, upd);
            if (!res.ok || !res.value_opt.has_value()) {
                Napi::Error::New(env, res.error_message).ThrowAsJavaScriptException();
                return env.Null();
            }
            Napi::Object out = Napi::Object::New(env);
            out.Set("item", item_to_js(env, *res.value_opt));
            out.Set("bounds", bounds_to_js(env, get_engine().get_workspace_bounds()));
            return out;
        } catch (const std::exception &ex) {
            Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
            return env.Null();
        }
    }

    Napi::Value reset_item_size_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 1 || !info[0].IsString()) {
            Napi::TypeError::New(env, "必须提供图片 ID").ThrowAsJavaScriptException();
            return env.Null();
        }
        try {
            auto res = get_engine().reset_item_to_original_size(info[0].As<Napi::String>().Utf8Value());
            if (!res.ok || !res.value_opt.has_value()) {
                Napi::Error::New(env, res.error_message).ThrowAsJavaScriptException();
                return env.Null();
            }
            Napi::Object out = Napi::Object::New(env);
            out.Set("item", item_to_js(env, *res.value_opt));
            out.Set("bounds", bounds_to_js(env, get_engine().get_workspace_bounds()));
            return out;
        } catch (const std::exception &ex) {
            Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
            return env.Null();
        }
    }

    Napi::Value reorder_item_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString()) {
            Napi::TypeError::New(env, "参数无效").ThrowAsJavaScriptException();
            return env.Null();
        }
        auto res = get_engine().reorder_item(info[0].As<Napi::String>().Utf8Value(),
                                             info[1].As<Napi::String>().Utf8Value());
        if (!res.ok || !res.value_opt.has_value()) {
            Napi::Error::New(env, res.error_message).ThrowAsJavaScriptException();
            return env.Null();
        }
        return snapshot_to_js(env, *res.value_opt);
    }

    Napi::Value update_snap_settings_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 1 || !info[0].IsObject()) {
            Napi::TypeError::New(env, "必须提供吸附设置对象").ThrowAsJavaScriptException();
            return env.Null();
        }
        Napi::Object obj = info[0].As<Napi::Object>();
        SnapSettings s = get_engine().get_snapshot(false).snap_settings;
        if (obj.Has("snapToGrid") && obj.Get("snapToGrid").IsBoolean()) {
            s.snap_to_grid = obj.Get("snapToGrid").As<Napi::Boolean>().Value();
        }
        if (obj.Has("snapToImages") && obj.Get("snapToImages").IsBoolean()) {
            s.snap_to_images = obj.Get("snapToImages").As<Napi::Boolean>().Value();
        }
        if (obj.Has("gridSize") && obj.Get("gridSize").IsNumber()) {
            s.grid_size = obj.Get("gridSize").As<Napi::Number>().DoubleValue();
        }
        if (obj.Has("threshold") && obj.Get("threshold").IsNumber()) {
            s.threshold = obj.Get("threshold").As<Napi::Number>().DoubleValue();
        }
        return snap_settings_to_js(env, get_engine().update_snap_settings(s));
    }

    Napi::Value compute_snap_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 1 || !info[0].IsObject()) {
            Napi::TypeError::New(env, "参数无效").ThrowAsJavaScriptException();
            return env.Null();
        }
        Napi::Object obj = info[0].As<Napi::Object>();
        const std::string item_id = obj.Has("itemId") ? obj.Get("itemId").As<Napi::String>().Utf8Value() : "";
        const double x = obj.Get("x").As<Napi::Number>().DoubleValue();
        const double y = obj.Get("y").As<Napi::Number>().DoubleValue();
        const double width = obj.Get("width").As<Napi::Number>().DoubleValue();
        const double height = obj.Get("height").As<Napi::Number>().DoubleValue();
        const std::string mode = obj.Has("mode") ? obj.Get("mode").As<Napi::String>().Utf8Value() : "move";

        const SnapResult snap = get_engine().compute_snap(item_id, x, y, width, height, mode);
        Napi::Object out = Napi::Object::New(env);
        out.Set("x", Napi::Number::New(env, snap.x));
        out.Set("y", Napi::Number::New(env, snap.y));
        out.Set("width", Napi::Number::New(env, snap.width));
        out.Set("height", Napi::Number::New(env, snap.height));
        out.Set("snappedX", Napi::Boolean::New(env, snap.snapped_x));
        out.Set("snappedY", Napi::Boolean::New(env, snap.snapped_y));

        Napi::Array guides = Napi::Array::New(env, snap.guides.size());
        for (std::size_t i = 0; i < snap.guides.size(); ++i) {
            Napi::Object g = Napi::Object::New(env);
            g.Set("orientation", Napi::String::New(env, snap.guides[i].orientation));
            g.Set("position", Napi::Number::New(env, snap.guides[i].position));
            g.Set("start", Napi::Number::New(env, snap.guides[i].start));
            g.Set("end", Napi::Number::New(env, snap.guides[i].end));
            g.Set("source", Napi::String::New(env, snap.guides[i].source));
            guides.Set(static_cast<std::uint32_t>(i), g);
        }
        out.Set("guides", guides);
        return out;
    }

    Napi::Value get_item_exif_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 1 || !info[0].IsString()) {
            Napi::TypeError::New(env, "必须提供图片 ID").ThrowAsJavaScriptException();
            return env.Null();
        }
        auto res = get_engine().get_item_exif(info[0].As<Napi::String>().Utf8Value());
        if (!res.ok || !res.value_opt.has_value()) {
            Napi::Error::New(env, res.error_message).ThrowAsJavaScriptException();
            return env.Null();
        }
        return exif_to_js(env, *res.value_opt);
    }

    Napi::Value strip_item_exif_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        auto deferred = Napi::Promise::Deferred::New(env);
        if (info.Length() < 1 || !info[0].IsString()) {
            deferred.Reject(make_error_object(env, "INVALID_ARGUMENT", "必须提供图片 ID"));
            return deferred.Promise();
        }
        const bool persist = info.Length() >= 2 && info[1].IsBoolean() && info[1].As<Napi::Boolean>().Value();
        auto *worker = new StripExifWorker(env, info[0].As<Napi::String>().Utf8Value(), persist, deferred);
        worker->Queue();
        return deferred.Promise();
    }

    Napi::Value export_canvas_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        auto deferred = Napi::Promise::Deferred::New(env);
        if (info.Length() < 1 || !info[0].IsObject()) {
            deferred.Reject(make_error_object(env, "INVALID_ARGUMENT", "必须提供导出选项"));
            return deferred.Promise();
        }
        Napi::Object obj = info[0].As<Napi::Object>();
        ExportOptions opts;
        if (obj.Has("outputPath") && obj.Get("outputPath").IsString()) {
            opts.output_path = obj.Get("outputPath").As<Napi::String>().Utf8Value();
        }
        if (obj.Has("format") && obj.Get("format").IsString()) {
            opts.format = obj.Get("format").As<Napi::String>().Utf8Value();
        }
        if (obj.Has("quality") && obj.Get("quality").IsNumber()) {
            opts.quality = obj.Get("quality").As<Napi::Number>().Int32Value();
        }
        if (obj.Has("scale") && obj.Get("scale").IsNumber()) {
            opts.scale = obj.Get("scale").As<Napi::Number>().DoubleValue();
        }
        if (obj.Has("transparentBackground") && obj.Get("transparentBackground").IsBoolean()) {
            opts.transparent_background = obj.Get("transparentBackground").As<Napi::Boolean>().Value();
        }
        opts.background = parse_color_arg(obj, "background", ColorRgba{255, 255, 255, 255});

        auto *worker = new ExportCanvasWorker(env, std::move(opts), deferred);
        worker->Queue();
        return deferred.Promise();
    }

    Napi::Value save_canvas_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        auto deferred = Napi::Promise::Deferred::New(env);
        std::string target_path;
        int quality = 92;
        bool transparent = true;
        ColorRgba bg{255, 255, 255, 255};

        if (info.Length() >= 1 && info[0].IsObject()) {
            Napi::Object obj = info[0].As<Napi::Object>();
            if (obj.Has("targetPath") && obj.Get("targetPath").IsString()) {
                target_path = obj.Get("targetPath").As<Napi::String>().Utf8Value();
            }
            if (obj.Has("quality") && obj.Get("quality").IsNumber()) {
                quality = obj.Get("quality").As<Napi::Number>().Int32Value();
            }
            if (obj.Has("transparentBackground") && obj.Get("transparentBackground").IsBoolean()) {
                transparent = obj.Get("transparentBackground").As<Napi::Boolean>().Value();
            }
            bg = parse_color_arg(obj, "background", bg);
        }

        auto *worker = new SaveCanvasWorker(env, std::move(target_path), quality, transparent, bg, deferred);
        worker->Queue();
        return deferred.Promise();
    }

    Napi::Value get_snapshot_fn(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        const bool include_previews =
            info.Length() >= 1 && info[0].IsBoolean() ? info[0].As<Napi::Boolean>().Value() : true;
        return snapshot_to_js(env, get_engine().get_snapshot(include_previews));
    }

    Napi::Object init(Napi::Env env, Napi::Object exports) {
        exports.Set("addImageFile", Napi::Function::New(env, add_image_file_fn));
        exports.Set("removeItem", Napi::Function::New(env, remove_item_fn));
        exports.Set("clearItems", Napi::Function::New(env, clear_items_fn));
        exports.Set("updateItemTransform", Napi::Function::New(env, update_item_transform_fn));
        exports.Set("resetItemSize", Napi::Function::New(env, reset_item_size_fn));
        exports.Set("reorderItem", Napi::Function::New(env, reorder_item_fn));
        exports.Set("updateSnapSettings", Napi::Function::New(env, update_snap_settings_fn));
        exports.Set("computeSnap", Napi::Function::New(env, compute_snap_fn));
        exports.Set("getItemExif", Napi::Function::New(env, get_item_exif_fn));
        exports.Set("stripItemExif", Napi::Function::New(env, strip_item_exif_fn));
        exports.Set("exportCanvas", Napi::Function::New(env, export_canvas_fn));
        exports.Set("saveCanvas", Napi::Function::New(env, save_canvas_fn));
        exports.Set("getSnapshot", Napi::Function::New(env, get_snapshot_fn));
        return exports;
    }

} // namespace

NODE_API_MODULE(image_manipulate_native, init)
