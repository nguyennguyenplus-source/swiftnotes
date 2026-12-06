#include "platform/linux/linux_gpu_backend.hpp"
#include "platform/linux/linux_pdf.hpp"
#include "platform/linux/linux_print.hpp"
#include "platform/linux/linux_renderer.hpp"
#include "swiftnote/app.hpp"

#include <fcntl.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <sys/file.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace swiftnote {

namespace {

uint64_t monotonic_ms() noexcept {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::string xdg_dir(const char* env_name, const char* fallback_rel) {
    if (const char* v = std::getenv(env_name); v && *v) {
        return std::string(v);
    }
    const char* home = std::getenv("HOME");
    std::string base = (home && *home) ? std::string(home) : std::string("/tmp");
    return base + "/" + fallback_rel;
}

uint32_t gdk_keyval_to_app_vk(guint keyval) noexcept {
    if (keyval >= 'a' && keyval <= 'z') return static_cast<uint32_t>(keyval - 'a' + 'A');
    if (keyval >= 'A' && keyval <= 'Z') return static_cast<uint32_t>(keyval);
    if (keyval >= '0' && keyval <= '9') return static_cast<uint32_t>(keyval);
    if (keyval >= GDK_KEY_KP_0 && keyval <= GDK_KEY_KP_9) {
        return static_cast<uint32_t>(0x60 + (keyval - GDK_KEY_KP_0));
    }
    switch (keyval) {
    case GDK_KEY_BackSpace:    return 0x08;
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab: return 0x09;
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:     return 0x0D;
    case GDK_KEY_Shift_L:
    case GDK_KEY_Shift_R:      return 0x10;
    case GDK_KEY_Escape:       return 0x1B;
    case GDK_KEY_space:        return 0x20;
    case GDK_KEY_Page_Up:      return 0x21;
    case GDK_KEY_Page_Down:    return 0x22;
    case GDK_KEY_End:          return 0x23;
    case GDK_KEY_Home:         return 0x24;
    case GDK_KEY_Left:         return 0x25;
    case GDK_KEY_Up:           return 0x26;
    case GDK_KEY_Right:        return 0x27;
    case GDK_KEY_Down:         return 0x28;
    case GDK_KEY_Delete:       return 0x2E;
    case GDK_KEY_F6:           return 0x75;
    case GDK_KEY_F11:          return 0x7A;
    case GDK_KEY_plus:
    case GDK_KEY_equal:        return 0xBB;
    case GDK_KEY_minus:        return 0xBD;
    case GDK_KEY_KP_Add:       return 0x6B;
    case GDK_KEY_KP_Subtract:  return 0x6D;
    case GDK_KEY_backslash:    return 0xDC;
    default:                   return 0;
    }
}

// ---- Zero-Dependency PipeWire / PulseAudio Runtime Audio Bridge ----
class LinuxAudioEngine {
public:
    ~LinuxAudioEngine() {
        if (recording_.load()) {
            uint32_t sr = 16000;
            uint16_t ch = 1;
            (void)stop_record(sr, ch);
        }
        stop_playback();
    }

    bool start_record() {
        if (recording_.load()) return true;
        std::string prog;
        std::vector<std::string> args;
        if (gchar* p = g_find_program_in_path("parec")) {
            prog = p;
            g_free(p);
            args = {prog, "--raw", "--format=s16le", "--rate=16000", "--channels=1"};
        } else if (gchar* p = g_find_program_in_path("pw-record")) {
            prog = p;
            g_free(p);
            args = {prog, "--format=s16", "--rate=16000", "--channels=1", "-"};
        } else {
            return false;
        }

        int pipefd[2]{-1, -1};
        if (pipe(pipefd) != 0) return false;
        const pid_t pid = fork();
        if (pid < 0) {
            close(pipefd[0]);
            close(pipefd[1]);
            return false;
        }
        if (pid == 0) {
            dup2(pipefd[1], STDOUT_FILENO);
            close(pipefd[0]);
            close(pipefd[1]);
            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for (auto& a : args) argv.push_back(a.data());
            argv.push_back(nullptr);
            execvp(argv[0], argv.data());
            _exit(127);
        }
        close(pipefd[1]);
        rec_pid_ = pid;
        rec_fd_ = pipefd[0];
        {
            std::lock_guard<std::mutex> lock(rec_mtx_);
            recorded_.clear();
        }
        recording_.store(true);
        rec_thread_ = std::thread([this]() {
            int16_t chunk[2048]{};
            while (recording_.load()) {
                const ssize_t n = read(rec_fd_, chunk, sizeof(chunk));
                if (n <= 0) break;
                const size_t samples = static_cast<size_t>(n) / sizeof(int16_t);
                std::lock_guard<std::mutex> lock(rec_mtx_);
                if (recorded_.size() + samples <= 16000u * 3600u) {
                    recorded_.insert(recorded_.end(), chunk, chunk + samples);
                }
            }
        });
        return true;
    }

    std::vector<int16_t> stop_record(uint32_t& out_sr, uint16_t& out_ch) {
        out_sr = 16000u;
        out_ch = 1u;
        recording_.store(false);
        if (rec_pid_ > 0) {
            kill(rec_pid_, SIGTERM);
            int st = 0;
            waitpid(rec_pid_, &st, 0);
            rec_pid_ = -1;
        }
        if (rec_fd_ >= 0) {
            close(rec_fd_);
            rec_fd_ = -1;
        }
        if (rec_thread_.joinable()) {
            rec_thread_.join();
        }
        std::lock_guard<std::mutex> lock(rec_mtx_);
        std::vector<int16_t> out = std::move(recorded_);
        recorded_.clear();
        return out;
    }

    bool play_wav(const uint8_t* wav_bytes, size_t wav_len) {
        if (!wav_bytes || wav_len < 44) return false;
        stop_playback();
        std::string prog;
        for (const char* cand : {"paplay", "pw-play", "aplay"}) {
            if (gchar* p = g_find_program_in_path(cand)) {
                prog = p;
                g_free(p);
                break;
            }
        }
        if (prog.empty()) return false;

        play_tmp_path_ = (std::filesystem::temp_directory_path() /
            ("swiftnote_play_" + std::to_string(static_cast<long long>(getpid())) + ".wav")).string();
        {
            std::ofstream ofs(play_tmp_path_, std::ios::binary | std::ios::trunc);
            if (!ofs) return false;
            ofs.write(reinterpret_cast<const char*>(wav_bytes), static_cast<std::streamsize>(wav_len));
            if (!ofs) return false;
        }

        const pid_t pid = fork();
        if (pid < 0) return false;
        if (pid == 0) {
            char* argv[3] = {prog.data(), play_tmp_path_.data(), nullptr};
            execvp(argv[0], argv);
            _exit(127);
        }
        play_pid_ = pid;
        return true;
    }

    void stop_playback() {
        if (play_pid_ > 0) {
            kill(play_pid_, SIGTERM);
            int st = 0;
            waitpid(play_pid_, &st, 0);
            play_pid_ = -1;
        }
        if (!play_tmp_path_.empty()) {
            std::error_code ec;
            std::filesystem::remove(play_tmp_path_, ec);
            play_tmp_path_.clear();
        }
    }

private:
    std::atomic<bool>    recording_{false};
    pid_t                rec_pid_ = -1;
    int                  rec_fd_ = -1;
    std::thread          rec_thread_;
    std::mutex           rec_mtx_;
    std::vector<int16_t> recorded_;

    pid_t                play_pid_ = -1;
    std::string          play_tmp_path_;
};

struct LinuxWindowState {
    GtkWidget*                        window = nullptr;
    GtkWidget*                        area = nullptr;
    GtkIMContext*                     im_context = nullptr;
    std::unique_ptr<LinuxRenderer>    renderer;
    std::unique_ptr<LinuxAudioEngine> audio_engine;
    std::unique_ptr<SwiftNoteApp>     app;

    guint    idle_timer_id = 0;
    uint32_t active_timer_delay_ms = 0xFFFFFFFFu;
    bool     fullscreen = false;
    bool    was_minimized = false;
    bool    mouse_down = false;
    guint   mouse_button = 0;
    bool    stylus_down = false;
    float   last_x = 0.0f;
    float   last_y = 0.0f;
    std::string startup_path;

    void schedule_next_tick();
    void request_redraw();
};

gboolean on_idle_timer(gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    st->idle_timer_id = 0;
    st->active_timer_delay_ms = 0xFFFFFFFFu;
    if (st->app) {
        st->app->tick_background_tasks();
    }
    if (st->area) {
        gtk_widget_queue_draw(st->area);
    }
    st->schedule_next_tick();
    return G_SOURCE_REMOVE;
}

void LinuxWindowState::schedule_next_tick() {
    if (!app) return;
    const uint32_t wait_ms = app->next_idle_wait_ms();
    if (wait_ms == 0xFFFFFFFFu) {
        if (idle_timer_id != 0) {
            g_source_remove(idle_timer_id);
            idle_timer_id = 0;
            active_timer_delay_ms = 0xFFFFFFFFu;
        }
        return; // True 0% idle CPU: zero timers armed!
    }
    const uint32_t delay = (wait_ms == 0u) ? 8u : wait_ms;
    if (idle_timer_id != 0 && active_timer_delay_ms == delay) {
        return; // Already armed for the same cadence; avoid churn on 240Hz motion!
    }
    if (idle_timer_id != 0) {
        g_source_remove(idle_timer_id);
        idle_timer_id = 0;
    }
    active_timer_delay_ms = delay;
    idle_timer_id = g_timeout_add(static_cast<guint>(delay), on_idle_timer, this);
}

void LinuxWindowState::request_redraw() {
    if (area) {
        gtk_widget_queue_draw(area);
    }
    schedule_next_tick();
}

// ---- Synchronous GTK4 File Dialog helpers (native XDG Portal on Wayland/KDE/GNOME) ----

struct FileDialogCtx {
    GMainLoop*  loop = nullptr;
    std::string result;
};

std::string run_open_dialog(GtkWindow* parent) {
    GtkFileDialog* dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Open Swift note / PDF / Xournal++");
    FileDialogCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gtk_file_dialog_open(
        dlg,
        parent,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<FileDialogCtx*>(ud);
            GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                if (char* p = g_file_get_path(f)) {
                    c->result = p;
                    g_free(p);
                }
                g_object_unref(f);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    g_object_unref(dlg);
    return ctx.result;
}

std::string run_open_image_dialog(GtkWindow* parent) {
    GtkFileDialog* dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Import Image");
    GtkFileFilter* img_filter = gtk_file_filter_new();
    gtk_file_filter_set_name(img_filter, "Image Files (*.png, *.jpg, *.jpeg, *.bmp, *.gif, *.webp)");
    gtk_file_filter_add_mime_type(img_filter, "image/png");
    gtk_file_filter_add_mime_type(img_filter, "image/jpeg");
    gtk_file_filter_add_mime_type(img_filter, "image/bmp");
    gtk_file_filter_add_mime_type(img_filter, "image/gif");
    gtk_file_filter_add_mime_type(img_filter, "image/webp");
    gtk_file_dialog_set_default_filter(dlg, img_filter);
    g_object_unref(img_filter);

    FileDialogCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gtk_file_dialog_open(
        dlg,
        parent,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<FileDialogCtx*>(ud);
            GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                if (char* p = g_file_get_path(f)) {
                    c->result = p;
                    g_free(p);
                }
                g_object_unref(f);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    g_object_unref(dlg);
    return ctx.result;
}

std::string run_save_dialog(GtkWindow* parent, const std::string& default_name) {
    GtkFileDialog* dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Save Swift note");
    gtk_file_dialog_set_initial_name(dlg, default_name.c_str());
    FileDialogCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gtk_file_dialog_save(
        dlg,
        parent,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<FileDialogCtx*>(ud);
            GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                if (char* p = g_file_get_path(f)) {
                    c->result = p;
                    g_free(p);
                }
                g_object_unref(f);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    g_object_unref(dlg);
    return ctx.result;
}

std::string run_pick_folder_dialog(GtkWindow* parent) {
    GtkFileDialog* dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Select Vault Folder");
    FileDialogCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gtk_file_dialog_select_folder(
        dlg,
        parent,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<FileDialogCtx*>(ud);
            GFile* f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                if (char* p = g_file_get_path(f)) {
                    c->result = p;
                    g_free(p);
                }
                g_object_unref(f);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    g_object_unref(dlg);
    return ctx.result;
}

std::string read_gtk_clipboard_text(GtkWidget* widget) {
    GdkClipboard* cb = gtk_widget_get_clipboard(widget);
    if (!cb) return {};
    FileDialogCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gdk_clipboard_read_text_async(
        cb,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<FileDialogCtx*>(ud);
            if (char* txt = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(src), res, nullptr)) {
                c->result = txt;
                g_free(txt);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    return ctx.result;
}

ClipboardImageData read_gtk_clipboard_image(GtkWidget* widget) {
    ClipboardImageData out{};
    GdkClipboard* cb = gtk_widget_get_clipboard(widget);
    if (!cb) return out;
    struct ImgCtx {
        GMainLoop*         loop = nullptr;
        ClipboardImageData data;
    };
    ImgCtx ctx{g_main_loop_new(nullptr, FALSE), {}};
    gdk_clipboard_read_texture_async(
        cb,
        nullptr,
        [](GObject* src, GAsyncResult* res, gpointer ud) {
            auto* c = static_cast<ImgCtx*>(ud);
            if (GdkTexture* tex = gdk_clipboard_read_texture_finish(GDK_CLIPBOARD(src), res, nullptr)) {
                if (GBytes* png = gdk_texture_save_to_png_bytes(tex)) {
                    gsize sz = 0;
                    const auto* ptr = static_cast<const uint8_t*>(g_bytes_get_data(png, &sz));
                    if (ptr && sz > 0) {
                        c->data.is_png = true;
                        c->data.width = static_cast<uint32_t>(gdk_texture_get_width(tex));
                        c->data.height = static_cast<uint32_t>(gdk_texture_get_height(tex));
                        c->data.bytes.assign(ptr, ptr + sz);
                    }
                    g_bytes_unref(png);
                }
                g_object_unref(tex);
            }
            g_main_loop_quit(c->loop);
        },
        &ctx
    );
    g_main_loop_run(ctx.loop);
    g_main_loop_unref(ctx.loop);
    return ctx.data;
}

bool ends_with_ci_ascii(const std::string& s, const char* ext) {
    const size_t elen = std::strlen(ext);
    if (s.size() < elen) return false;
    const size_t off = s.size() - elen;
    for (size_t i = 0; i < elen; ++i) {
        const char a = (s[off + i] >= 'A' && s[off + i] <= 'Z') ? static_cast<char>(s[off + i] + 32) : s[off + i];
        const char b = (ext[i] >= 'A' && ext[i] <= 'Z') ? static_cast<char>(ext[i] + 32) : ext[i];
        if (a != b) return false;
    }
    return true;
}

ClipboardImageData load_linux_image_file(const std::string& path) {
    ClipboardImageData out{};
    if (path.empty()) return out;

    // Fast path for PNG: read raw file bytes directly without re-encoding.
    if (ends_with_ci_ascii(path, ".png")) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return out;
        const auto sz = f.tellg();
        if (sz > 16 && sz <= 64LL * 1024LL * 1024LL) {
            f.seekg(0, std::ios::beg);
            out.bytes.resize(static_cast<size_t>(sz));
            if (f.read(reinterpret_cast<char*>(out.bytes.data()), sz)) {
                out.is_png = true;
            } else {
                out.bytes.clear();
            }
        }
        return out;
    }

    // Decode JPEG / BMP / GIF / TIFF / WEBP via GTK4 GdkTexture (0 extra dependencies).
    if (GdkTexture* tex = gdk_texture_new_from_filename(path.c_str(), nullptr)) {
        if (GBytes* png = gdk_texture_save_to_png_bytes(tex)) {
            gsize sz = 0;
            const auto* ptr = static_cast<const uint8_t*>(g_bytes_get_data(png, &sz));
            if (ptr && sz > 0) {
                out.is_png = true;
                out.width = static_cast<uint32_t>(gdk_texture_get_width(tex));
                out.height = static_cast<uint32_t>(gdk_texture_get_height(tex));
                out.bytes.assign(ptr, ptr + sz);
            }
            g_bytes_unref(png);
        }
        g_object_unref(tex);
    }
    return out;
}

gboolean on_drop_files(GtkDropTarget* /*target*/, const GValue* value, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app || !value) return FALSE;

    std::vector<std::string> paths;
    if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
        auto* list = static_cast<GdkFileList*>(g_value_get_boxed(value));
        if (list) {
            GSList* files = gdk_file_list_get_files(list);
            for (GSList* it = files; it != nullptr; it = it->next) {
                if (auto* f = static_cast<GFile*>(it->data)) {
                    if (char* p = g_file_get_path(f)) {
                        paths.emplace_back(p);
                        g_free(p);
                    }
                }
            }
            g_slist_free(files);
        }
    } else if (G_VALUE_HOLDS(value, G_TYPE_FILE)) {
        if (auto* f = static_cast<GFile*>(g_value_get_object(value))) {
            if (char* p = g_file_get_path(f)) {
                paths.emplace_back(p);
                g_free(p);
            }
        }
    }

    if (paths.empty()) return FALSE;
    st->app->on_files_dropped(paths, static_cast<float>(x), static_cast<float>(y));
    return TRUE;
}

gboolean on_window_close_request(GtkWindow* /*win*/, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (st && st->app && !st->app->on_window_close_requested()) {
        return TRUE; // Keep window open while UnsavedModal is active
    }
    return FALSE; // Allow GTK to close the window
}

void on_toplevel_state_notify(GObject* obj, GParamSpec* /*pspec*/, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return;
    const GdkToplevelState state = gdk_toplevel_get_state(GDK_TOPLEVEL(obj));
    const bool minimized = (state & GDK_TOPLEVEL_STATE_MINIMIZED) != 0;
    if (minimized && !st->was_minimized) {
        st->app->on_window_minimized();
    }
    st->was_minimized = minimized;
}

void on_window_realize(GtkWidget* widget, gpointer user_data) {
    if (GdkSurface* surf = gtk_native_get_surface(GTK_NATIVE(widget))) {
        if (GDK_IS_TOPLEVEL(surf)) {
            g_signal_connect(surf, "notify::state", G_CALLBACK(on_toplevel_state_notify), user_data);
        }
    }
}

// ---- Drawing & Event Callbacks ----

void on_draw(GtkDrawingArea* area, cairo_t* cr, int width, int height, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->renderer || !st->app) return;
    const float scale = static_cast<float>(std::max(1, gtk_widget_get_scale_factor(GTK_WIDGET(area))));
    st->renderer->set_frame_cairo(cr, static_cast<float>(width), static_cast<float>(height), 96.0f * scale);
    st->app->render_frame();
    st->schedule_next_tick();
}

void on_resize_area(GtkDrawingArea* /*area*/, int width, int height, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (st && st->app) {
        st->app->on_resize(static_cast<float>(width), static_cast<float>(height));
    }
}

PointerPacket make_stylus_packet(GtkGestureStylus* stylus, double x, double y) {
    PointerPacket pkt{};
    pkt.screen_x = static_cast<float>(x);
    pkt.screen_y = static_cast<float>(y);
    pkt.device = PointerDevice::Pen;
    pkt.pointer_id = 1;
    pkt.timestamp_ms = monotonic_ms();

    double p = 0.5, tx = 0.0, ty = 0.0;
    if (gtk_gesture_stylus_get_axis(stylus, GDK_AXIS_PRESSURE, &p)) {
        pkt.pressure = static_cast<float>(std::clamp(p, 0.0, 1.0));
    }
    if (gtk_gesture_stylus_get_axis(stylus, GDK_AXIS_XTILT, &tx)) {
        pkt.tilt_x = static_cast<float>(std::clamp(tx, -1.0, 1.0));
    }
    if (gtk_gesture_stylus_get_axis(stylus, GDK_AXIS_YTILT, &ty)) {
        pkt.tilt_y = static_cast<float>(std::clamp(ty, -1.0, 1.0));
    }
    if (GdkDeviceTool* tool = gtk_gesture_stylus_get_device_tool(stylus)) {
        pkt.eraser_tip = (gdk_device_tool_get_tool_type(tool) == GDK_DEVICE_TOOL_TYPE_ERASER);
    }
    pkt.left_button = true;
    return pkt;
}

void on_stylus_proximity(GtkGestureStylus* /*stylus*/, double /*x*/, double /*y*/, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (st && st->app) st->app->on_pen_proximity(true);
}

void on_stylus_down(GtkGestureStylus* stylus, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return;
    gtk_widget_grab_focus(st->area);
    st->stylus_down = true;
    st->last_x = static_cast<float>(x);
    st->last_y = static_cast<float>(y);
    st->app->on_pointer_down(make_stylus_packet(stylus, x, y));
}

void on_stylus_motion(GtkGestureStylus* stylus, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return;
    st->last_x = static_cast<float>(x);
    st->last_y = static_cast<float>(y);
    if (!st->stylus_down) {
        st->app->on_hover_move(static_cast<float>(x), static_cast<float>(y));
        return;
    }

    // Drain 240Hz+ Wayland/XInput2 stylus backlog into batched FFI samples.
    // Note: gtk_gesture_stylus_get_backlog() ALREADY converts X/Y into widget-local
    // coordinates inside GTK4 (unlike gdk_event_get_history() which is surface-relative),
    // so we MUST NOT add (x - ev_sx, y - ev_sy) here or backlog points shift by the titlebar/CSD offset!
    constexpr double kMaxHistoryJumpSq = 350.0 * 350.0;
    GdkTimeCoord* backlog = nullptr;
    guint n_elems = 0;
    std::vector<PointerPacket> batch;
    const bool eraser_tip = [&]() {
        if (GdkDeviceTool* tool = gtk_gesture_stylus_get_device_tool(stylus)) {
            return gdk_device_tool_get_tool_type(tool) == GDK_DEVICE_TOOL_TYPE_ERASER;
        }
        return false;
    }();
    if (gtk_gesture_stylus_get_backlog(stylus, &backlog, &n_elems) && backlog && n_elems > 0) {
        batch.reserve(n_elems + 1);
        for (guint i = 0; i < n_elems; ++i) {
            const double hx = (backlog[i].flags & GDK_AXIS_FLAG_X) ? backlog[i].axes[GDK_AXIS_X] : x;
            const double hy = (backlog[i].flags & GDK_AXIS_FLAG_Y) ? backlog[i].axes[GDK_AXIS_Y] : y;
            if (!std::isfinite(hx) || !std::isfinite(hy)) continue;
            const double jx = hx - x;
            const double jy = hy - y;
            if (jx * jx + jy * jy > kMaxHistoryJumpSq) continue;

            PointerPacket pkt{};
            pkt.device = PointerDevice::Pen;
            pkt.pointer_id = 1;
            pkt.eraser_tip = eraser_tip;
            pkt.left_button = true;
            pkt.timestamp_ms = static_cast<uint64_t>(backlog[i].time);
            pkt.screen_x = static_cast<float>(hx);
            pkt.screen_y = static_cast<float>(hy);
            pkt.pressure = (backlog[i].flags & GDK_AXIS_FLAG_PRESSURE)
                ? static_cast<float>(std::clamp(backlog[i].axes[GDK_AXIS_PRESSURE], 0.0, 1.0))
                : 0.5f;
            pkt.tilt_x = (backlog[i].flags & GDK_AXIS_FLAG_XTILT)
                ? static_cast<float>(std::clamp(backlog[i].axes[GDK_AXIS_XTILT], -1.0, 1.0))
                : 0.0f;
            pkt.tilt_y = (backlog[i].flags & GDK_AXIS_FLAG_YTILT)
                ? static_cast<float>(std::clamp(backlog[i].axes[GDK_AXIS_YTILT], -1.0, 1.0))
                : 0.0f;
            batch.push_back(pkt);
        }
        g_free(backlog);
    }
    batch.push_back(make_stylus_packet(stylus, x, y));
    st->app->on_pointer_move_batch(batch.data(), batch.size());
}

void on_stylus_up(GtkGestureStylus* stylus, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return;
    st->stylus_down = false;
    st->app->on_pointer_up(make_stylus_packet(stylus, x, y));
}

void on_mouse_pressed(GtkGestureClick* click, int n_press, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app || st->stylus_down) return;
    gtk_widget_grab_focus(st->area);
    const guint btn = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(click));
    st->last_x = static_cast<float>(x);
    st->last_y = static_cast<float>(y);
    if (n_press == 2 && btn == GDK_BUTTON_PRIMARY) {
        st->app->on_double_click(static_cast<float>(x), static_cast<float>(y));
        return;
    }
    st->mouse_down = true;
    st->mouse_button = btn;
    PointerPacket pkt{};
    pkt.screen_x = static_cast<float>(x);
    pkt.screen_y = static_cast<float>(y);
    pkt.pressure = 0.55f;
    pkt.timestamp_ms = monotonic_ms();
    pkt.pointer_id = 2;
    pkt.device = PointerDevice::Mouse;
    pkt.left_button = (btn == GDK_BUTTON_PRIMARY);
    pkt.middle_button = (btn == GDK_BUTTON_MIDDLE);
    pkt.right_button = (btn == GDK_BUTTON_SECONDARY);
    st->app->on_pointer_down(pkt);
}

void on_mouse_released(GtkGestureClick* click, int /*n_press*/, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app || !st->mouse_down) return;
    const guint btn = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(click));
    st->mouse_down = false;
    PointerPacket pkt{};
    pkt.screen_x = static_cast<float>(x);
    pkt.screen_y = static_cast<float>(y);
    pkt.pressure = 0.55f;
    pkt.timestamp_ms = monotonic_ms();
    pkt.pointer_id = 2;
    pkt.device = PointerDevice::Mouse;
    pkt.left_button = (btn == GDK_BUTTON_PRIMARY);
    pkt.middle_button = (btn == GDK_BUTTON_MIDDLE);
    pkt.right_button = (btn == GDK_BUTTON_SECONDARY);
    st->app->on_pointer_up(pkt);
}

void on_motion(GtkEventControllerMotion* ctrl, double x, double y, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app || st->stylus_down) return;
    st->last_x = static_cast<float>(x);
    st->last_y = static_cast<float>(y);
    if (st->mouse_down) {
        const uint64_t now_ms = monotonic_ms();
        const bool lb = (st->mouse_button == GDK_BUTTON_PRIMARY);
        const bool mb = (st->mouse_button == GDK_BUTTON_MIDDLE);
        const bool rb = (st->mouse_button == GDK_BUTTON_SECONDARY);

        // Drain coalesced mouse/virtual-tablet history (crucial on VMware & high-Hz mice!)
        std::vector<PointerPacket> batch;
        if (GdkEvent* ev = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(ctrl))) {
            double ev_sx = 0.0, ev_sy = 0.0;
            const bool has_pos = gdk_event_get_position(ev, &ev_sx, &ev_sy);
            const double off_x = has_pos ? (x - ev_sx) : 0.0;
            const double off_y = has_pos ? (y - ev_sy) : 0.0;
            guint n_hist = 0;
            if (GdkTimeCoord* hist = gdk_event_get_history(ev, &n_hist); hist && n_hist > 0) {
                constexpr double kMaxHistoryJumpSq = 350.0 * 350.0;
                batch.reserve(n_hist + 1);
                for (guint i = 0; i < n_hist; ++i) {
                    if ((hist[i].flags & (GDK_AXIS_FLAG_X | GDK_AXIS_FLAG_Y)) != (GDK_AXIS_FLAG_X | GDK_AXIS_FLAG_Y)) {
                        continue;
                    }
                    const double hx = hist[i].axes[GDK_AXIS_X] + off_x;
                    const double hy = hist[i].axes[GDK_AXIS_Y] + off_y;
                    if (!std::isfinite(hx) || !std::isfinite(hy)) continue;
                    const double jx = hx - x;
                    const double jy = hy - y;
                    if (jx * jx + jy * jy > kMaxHistoryJumpSq) continue;

                    PointerPacket hp{};
                    hp.screen_x = static_cast<float>(hx);
                    hp.screen_y = static_cast<float>(hy);
                    hp.pressure = 0.55f;
                    hp.timestamp_ms = static_cast<uint64_t>(hist[i].time);
                    hp.pointer_id = 2;
                    hp.device = PointerDevice::Mouse;
                    hp.left_button = lb;
                    hp.middle_button = mb;
                    hp.right_button = rb;
                    batch.push_back(hp);
                }
                g_free(hist);
            }
        }

        PointerPacket pkt{};
        pkt.screen_x = static_cast<float>(x);
        pkt.screen_y = static_cast<float>(y);
        pkt.pressure = 0.55f;
        pkt.timestamp_ms = now_ms;
        pkt.pointer_id = 2;
        pkt.device = PointerDevice::Mouse;
        pkt.left_button = lb;
        pkt.middle_button = mb;
        pkt.right_button = rb;
        if (batch.empty()) {
            st->app->on_pointer_move_batch(&pkt, 1);
        } else {
            batch.push_back(pkt);
            st->app->on_pointer_move_batch(batch.data(), batch.size());
        }
    } else {
        st->app->on_hover_move(static_cast<float>(x), static_cast<float>(y));
    }
}

gboolean on_scroll(GtkEventControllerScroll* ctrl, double /*dx*/, double dy, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return FALSE;
    const GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(ctrl));
    const bool is_ctrl = (mods & GDK_CONTROL_MASK) != 0;
    const bool is_shift = (mods & GDK_SHIFT_MASK) != 0;
    st->app->on_mouse_wheel(st->last_x, st->last_y, static_cast<float>(-dy), is_ctrl, is_shift);
    return TRUE;
}

void on_im_commit(GtkIMContext* /*im*/, const gchar* str, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app || !str) return;
    for (const char* p = str; *p; p = g_utf8_next_char(p)) {
        const gunichar ch = g_utf8_get_char(p);
        if (ch > 0) st->app->on_text_char(static_cast<uint32_t>(ch));
    }
}

gboolean on_key_pressed(GtkEventControllerKey* ctrl, guint keyval, guint /*keycode*/, GdkModifierType state, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return FALSE;
    const bool is_ctrl = (state & GDK_CONTROL_MASK) != 0;
    const bool is_shift = (state & GDK_SHIFT_MASK) != 0;
    const bool is_alt = (state & GDK_ALT_MASK) != 0;

    if (st->app->is_editing_text() && !is_ctrl && !is_alt && st->im_context) {
        if (GdkEvent* ev = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(ctrl))) {
            if (gtk_im_context_filter_keypress(st->im_context, ev)) {
                return TRUE;
            }
        }
    }

    const uint32_t vk = gdk_keyval_to_app_vk(keyval);
    if (vk != 0) {
        st->app->on_key_down(vk, is_ctrl, is_shift, is_alt);
        return TRUE;
    }

    if (st->app->is_editing_text() && !is_ctrl && !is_alt) {
        const gunichar uni = gdk_keyval_to_unicode(keyval);
        if (uni >= 32u) {
            st->app->on_text_char(static_cast<uint32_t>(uni));
            return TRUE;
        }
    }
    return FALSE;
}

void on_key_released(GtkEventControllerKey* /*ctrl*/, guint keyval, guint /*keycode*/, GdkModifierType /*state*/, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    if (!st || !st->app) return;
    const uint32_t vk = gdk_keyval_to_app_vk(keyval);
    if (vk != 0) st->app->on_key_up(vk);
}

void on_activate_common(GtkApplication* gapp, LinuxWindowState* st) {
    if (st->window) {
        gtk_window_present(GTK_WINDOW(st->window));
        return;
    }

    st->window = gtk_application_window_new(gapp);
    gtk_window_set_title(GTK_WINDOW(st->window), "Swift note S");
    gtk_window_set_default_size(GTK_WINDOW(st->window), 1366, 820);
    g_signal_connect(st->window, "close-request", G_CALLBACK(on_window_close_request), st);
    g_signal_connect(st->window, "realize", G_CALLBACK(on_window_realize), st);

    st->area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(st->area, TRUE);
    gtk_widget_set_vexpand(st->area, TRUE);
    gtk_widget_set_focusable(st->area, TRUE);
    gtk_widget_set_can_focus(st->area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->area), on_draw, st, nullptr);
    g_signal_connect(st->area, "resize", G_CALLBACK(on_resize_area), st);
    gtk_window_set_child(GTK_WINDOW(st->window), st->area);

    // Vietnamese IME support (Fcitx5 / IBus)
    st->im_context = gtk_im_multicontext_new();
    gtk_im_context_set_client_widget(st->im_context, st->area);
    g_signal_connect(st->im_context, "commit", G_CALLBACK(on_im_commit), st);

    // High-frequency Stylus controller (Wayland zwp_tablet_v2 / XInput2)
    GtkGesture* stylus = gtk_gesture_stylus_new();
    g_signal_connect(stylus, "proximity", G_CALLBACK(on_stylus_proximity), st);
    g_signal_connect(stylus, "down", G_CALLBACK(on_stylus_down), st);
    g_signal_connect(stylus, "motion", G_CALLBACK(on_stylus_motion), st);
    g_signal_connect(stylus, "up", G_CALLBACK(on_stylus_up), st);
    gtk_widget_add_controller(st->area, GTK_EVENT_CONTROLLER(stylus));

    // Mouse / Trackpad click & motion
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
    g_signal_connect(click, "pressed", G_CALLBACK(on_mouse_pressed), st);
    g_signal_connect(click, "released", G_CALLBACK(on_mouse_released), st);
    gtk_widget_add_controller(st->area, GTK_EVENT_CONTROLLER(click));

    GtkEventController* motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", G_CALLBACK(on_motion), st);
    gtk_widget_add_controller(st->area, motion);

    GtkEventController* scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), st);
    gtk_widget_add_controller(st->area, scroll);

    GtkEventController* key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), st);
    g_signal_connect(key_ctrl, "key-released", G_CALLBACK(on_key_released), st);
    gtk_widget_add_controller(st->area, key_ctrl);

    // Drag & Drop support (.swnote, .pdf, .xopp, images)
    GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(drop, "drop", G_CALLBACK(on_drop_files), st);
    gtk_widget_add_controller(st->area, GTK_EVENT_CONTROLLER(drop));

    PlatformHost host{};
    host.show_save_file_dialog = [st](const std::string& def, SaveFileKind) {
        return run_save_dialog(GTK_WINDOW(st->window), def);
    };
    host.show_open_file_dialog = [st]() {
        return run_open_dialog(GTK_WINDOW(st->window));
    };
    host.show_open_image_dialog = [st]() {
        return run_open_image_dialog(GTK_WINDOW(st->window));
    };
    host.show_pick_folder_dialog = [st]() {
        return run_pick_folder_dialog(GTK_WINDOW(st->window));
    };
    host.probe_pdf_file = [](const std::string& p) {
        return probe_linux_pdf_file(p);
    };
    host.rasterize_pdf_page_rgba = [](
        const std::string& sha,
        const uint8_t* bytes,
        size_t len,
        uint32_t pidx,
        uint32_t tw,
        uint32_t& ow,
        uint32_t& oh,
        std::vector<uint8_t>& rgba
    ) {
        return render_linux_pdf_page_rgba(sha, bytes, len, pidx, tw, ow, oh, rgba);
    };
    host.file_exists = [](const std::string& p) {
        std::error_code ec;
        return std::filesystem::is_regular_file(p, ec);
    };
    host.remove_file = [](const std::string& p) {
        std::error_code ec;
        return std::filesystem::remove(p, ec);
    };
    host.load_image_file = [](const std::string& p) {
        return load_linux_image_file(p);
    };
    host.read_clipboard_image = [st]() {
        return read_gtk_clipboard_image(st->area);
    };
    host.read_clipboard_text = [st]() {
        return read_gtk_clipboard_text(st->area);
    };
    host.write_clipboard_text = [st](const std::string& txt) {
        if (GdkClipboard* cb = gtk_widget_get_clipboard(st->area)) {
            gdk_clipboard_set_text(cb, txt.c_str());
        }
    };
    host.set_ime_caret_rect = [st](float x, float y, float h) {
        if (st->im_context) {
            GdkRectangle r{static_cast<int>(x), static_cast<int>(y), 2, std::max(12, static_cast<int>(h))};
            gtk_im_context_set_cursor_location(st->im_context, &r);
        }
    };
    host.get_settings_path = []() {
        const std::string dir = xdg_dir("XDG_CONFIG_HOME", ".config") + "/swiftnote";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir + "/settings.json";
    };
    host.get_draft_path = []() {
        const std::string dir = xdg_dir("XDG_STATE_HOME", ".local/state") + "/swiftnote";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        // Non-blocking flock isolates secondary multi-window drafts from the primary recovery draft.
        static int s_lock_fd = -1;
        static bool s_is_secondary = false;
        if (s_lock_fd < 0) {
            const std::string lock_path = dir + "/recovery_draft.lock";
            s_lock_fd = open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
            if (s_lock_fd >= 0 && flock(s_lock_fd, LOCK_EX | LOCK_NB) != 0) {
                s_is_secondary = true;
                close(s_lock_fd);
                s_lock_fd = -1;
            }
        }
        if (s_is_secondary) {
            return dir + "/recovery_draft_" + std::to_string(static_cast<long>(getpid())) + ".swnote";
        }
        return dir + "/recovery_draft.swnote";
    };
    host.is_system_dark_mode = []() {
        gboolean prefer_dark = FALSE;
        gchar* theme_name = nullptr;
        if (GtkSettings* s = gtk_settings_get_default()) {
            g_object_get(s, "gtk-application-prefer-dark-theme", &prefer_dark, "gtk-theme-name", &theme_name, nullptr);
        }
        bool dark = (prefer_dark == TRUE);
        if (theme_name) {
            std::string tn(theme_name);
            g_free(theme_name);
            if (tn.find("dark") != std::string::npos || tn.find("Dark") != std::string::npos) dark = true;
        }
        return dark;
    };
    host.is_system_reduced_motion = []() {
        gboolean anim = TRUE;
        if (GtkSettings* s = gtk_settings_get_default()) {
            g_object_get(s, "gtk-enable-animations", &anim, nullptr);
        }
        return anim == FALSE;
    };
    host.is_system_high_contrast = []() {
        gchar* theme_name = nullptr;
        if (GtkSettings* s = gtk_settings_get_default()) {
            g_object_get(s, "gtk-theme-name", &theme_name, nullptr);
        }
        bool hc = false;
        if (theme_name) {
            std::string tn(theme_name);
            g_free(theme_name);
            if (tn.find("HighContrast") != std::string::npos || tn.find("highcontrast") != std::string::npos) {
                hc = true;
            }
        }
        return hc;
    };
    host.open_new_window = [](const std::string& path) {
        char exe_buf[1024]{};
        const ssize_t n = readlink("/proc/self/exe", exe_buf, sizeof(exe_buf) - 1);
        if (n <= 0) return false;
        exe_buf[n] = '\0';
        std::vector<char*> argv;
        std::string exe_str(exe_buf);
        std::string flag("--new-window");
        std::string arg_path = path;
        argv.push_back(exe_str.data());
        argv.push_back(flag.data());
        if (!arg_path.empty()) argv.push_back(arg_path.data());
        argv.push_back(nullptr);
        GError* err = nullptr;
        const gboolean ok = g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_DEFAULT, nullptr, nullptr, nullptr, &err);
        if (err) g_error_free(err);
        return ok == TRUE;
    };
    host.print_pdf_file = [st](const std::string& pdf_path, const std::string& job_title) {
        return print_linux_pdf_file(GTK_WINDOW(st->window), pdf_path, job_title);
    };
    host.announce_a11y = [st](const std::string& msg) {
        if (!st->area || msg.empty()) return;
        gtk_accessible_update_property(
            GTK_ACCESSIBLE(st->area),
            GTK_ACCESSIBLE_PROPERTY_LABEL,
            msg.c_str(),
            -1
        );
#if GTK_CHECK_VERSION(4, 14, 0)
        gtk_accessible_announce(GTK_ACCESSIBLE(st->area), msg.c_str(), GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
#endif
    };
    host.set_titlebar_dark = [](bool dark) {
        if (GtkSettings* s = gtk_settings_get_default()) {
            g_object_set(s, "gtk-application-prefer-dark-theme", dark ? TRUE : FALSE, nullptr);
        }
    };
    host.toggle_fullscreen = [st]() {
        st->fullscreen = !st->fullscreen;
        if (st->fullscreen) gtk_window_fullscreen(GTK_WINDOW(st->window));
        else gtk_window_unfullscreen(GTK_WINDOW(st->window));
    };
    host.set_window_title = [st](const std::string& title) {
        if (st->window) gtk_window_set_title(GTK_WINDOW(st->window), title.c_str());
    };
    host.request_close_window = [st]() {
        if (st->window) gtk_window_close(GTK_WINDOW(st->window));
    };
    host.request_redraw = [st]() { st->request_redraw(); };
    host.now_ms = []() { return monotonic_ms(); };
    host.log_event = [](int, const char*, const std::string&) {};

    st->audio_engine = std::make_unique<LinuxAudioEngine>();
    host.audio_start_record = [ae = st->audio_engine.get()]() { return ae->start_record(); };
    host.audio_stop_record = [ae = st->audio_engine.get()](uint32_t& sr, uint16_t& ch) { return ae->stop_record(sr, ch); };
    host.audio_play_wav = [ae = st->audio_engine.get()](const uint8_t* ptr, size_t len) { return ae->play_wav(ptr, len); };
    host.audio_stop_playback = [ae = st->audio_engine.get()]() { ae->stop_playback(); };

    st->renderer = std::make_unique<LinuxRenderer>([st]() {
        g_idle_add(
            [](gpointer ud) -> gboolean {
                static_cast<LinuxWindowState*>(ud)->request_redraw();
                return G_SOURCE_REMOVE;
            },
            st
        );
    });
    st->app = std::make_unique<SwiftNoteApp>(std::move(host));
    st->app->attach_renderer(st->renderer.get());
    if (!st->startup_path.empty()) {
        st->app->open_startup_file(st->startup_path);
    }

    gtk_window_present(GTK_WINDOW(st->window));
    gtk_widget_grab_focus(st->area);
}

void on_open_files(GtkApplication* gapp, GFile** files, gint n_files, const gchar* /*hint*/, gpointer user_data) {
    auto* st = static_cast<LinuxWindowState*>(user_data);
    const bool already_open = (st->window != nullptr);
    std::vector<std::string> requested_paths;
    for (gint i = 0; i < n_files; ++i) {
        if (files && files[i]) {
            if (char* p = g_file_get_path(files[i])) {
                requested_paths.emplace_back(p);
                g_free(p);
            }
        }
    }
    if (!already_open) {
        if (!requested_paths.empty()) st->startup_path = requested_paths[0];
        on_activate_common(gapp, st);
        if (st->app) {
            for (size_t i = 1; i < requested_paths.size(); ++i) {
                st->app->action_open_in_new_tab(requested_paths[i]);
            }
        }
        return;
    }
    on_activate_common(gapp, st);
    if (st->app) {
        for (const auto& p : requested_paths) {
            st->app->action_open_in_new_tab(p);
        }
    }
}

void on_activate(GtkApplication* gapp, gpointer user_data) {
    on_activate_common(gapp, static_cast<LinuxWindowState*>(user_data));
}

} // namespace

} // namespace swiftnote

int main(int argc, char** argv) {
    bool new_window_mode = false;
    const char* cli_renderer = nullptr;
    std::vector<char*> gtk_argv;
    gtk_argv.reserve(static_cast<size_t>(argc) + 1);
    if (argc > 0) gtk_argv.push_back(argv[0]);
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--new-window") == 0) {
            new_window_mode = true;
            continue;
        }
        if (std::strncmp(argv[i], "--renderer=", 11) == 0) {
            cli_renderer = argv[i] + 11;
            continue;
        }
        gtk_argv.push_back(argv[i]);
    }
    int gtk_argc = static_cast<int>(gtk_argv.size());
    gtk_argv.push_back(nullptr);

    // Tier-1 Linux GPU/Vulkan selection: read saved pref via temporary engine probe & configure GSK_RENDERER
    uint32_t saved_renderer_pref = SN_LINUX_RENDERER_AUTO;
    {
        const std::string cfg_path = swiftnote::xdg_dir("XDG_CONFIG_HOME", ".config") + "/swiftnote/settings.json";
        if (SnEngine* probe_eng = sn_engine_new()) {
            if (sn_settings_load(probe_eng, cfg_path.c_str())) {
                SnUiPrefs up{};
                sn_ui_prefs_get(probe_eng, &up);
                saved_renderer_pref = up.linux_renderer_pref;
            }
            sn_engine_free(probe_eng);
        }
    }
    const swiftnote::LinuxGpuProbe gpu_probe = swiftnote::probe_linux_vulkan_support();
    const swiftnote::LinuxRendererMode resolved_mode =
        swiftnote::resolve_linux_renderer_mode(saved_renderer_pref, cli_renderer, gpu_probe);
    if (!std::getenv("GSK_RENDERER")) {
        if (resolved_mode == swiftnote::LinuxRendererMode::GpuVulkan) {
            setenv("GSK_RENDERER", "vulkan", 0);
        } else if (cli_renderer && std::strcmp(cli_renderer, "cairo") == 0) {
            setenv("GSK_RENDERER", "cairo", 0);
        }
    }

    swiftnote::LinuxWindowState state{};
    const GApplicationFlags app_flags = static_cast<GApplicationFlags>(
        G_APPLICATION_HANDLES_OPEN | (new_window_mode ? G_APPLICATION_NON_UNIQUE : 0)
    );
    GtkApplication* gapp = gtk_application_new("com.swiftnote.SwiftNoteS", app_flags);
    g_signal_connect(gapp, "activate", G_CALLBACK(swiftnote::on_activate), &state);
    g_signal_connect(gapp, "open", G_CALLBACK(swiftnote::on_open_files), &state);

    const int status = g_application_run(G_APPLICATION(gapp), gtk_argc, gtk_argv.data());

    if (state.idle_timer_id != 0) {
        g_source_remove(state.idle_timer_id);
        state.idle_timer_id = 0;
    }
    state.app.reset();
    state.renderer.reset();
    if (state.im_context) g_object_unref(state.im_context);
    swiftnote::shutdown_linux_pdf_worker();
    swiftnote::clear_linux_pdf_cache();
    g_object_unref(gapp);
    return status;
}
