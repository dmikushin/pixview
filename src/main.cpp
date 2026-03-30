#include <gtkmm.h>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include "app_window.hpp"

static bool ensure_display() {
    if (std::getenv("WAYLAND_DISPLAY")) return true;
    if (std::getenv("DISPLAY")) return true;

    // Try to find an X11 display
    namespace fs = std::filesystem;
    try {
        for (auto& entry : fs::directory_iterator("/tmp/.X11-unix")) {
            auto name = entry.path().filename().string();
            if (name.size() > 1 && name[0] == 'X') {
                std::string display = ":" + name.substr(1);
                setenv("DISPLAY", display.c_str(), 0);
                std::cerr << "pixview: no DISPLAY set, using auto-detected "
                          << display << "\n"
                          << "pixview: if this is unexpected, set DISPLAY= explicitly\n";
                return true;
            }
        }
    } catch (...) {}

    std::cerr << "pixview: no display found (DISPLAY and WAYLAND_DISPLAY are unset, "
                 "no X11 sockets in /tmp/.X11-unix/)\n";
    return false;
}

int main(int argc, char* argv[]) {
    if (!ensure_display()) return 1;

    bool singleton = false;
    std::string file_path;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--singleton") singleton = true;
        else if (arg[0] != '-') file_path = arg;
    }

    // Per-file singleton: each unique file gets its own app instance.
    // Same file opened twice → activates existing window.
    // --singleton → global singleton (one window for everything).
    std::string app_id = "org.pixview.app";
    auto flags = Gio::Application::Flags::HANDLES_OPEN;

    if (singleton) {
        // Global singleton: one instance for all files
    } else if (!file_path.empty()) {
        // Per-file singleton: unique app ID per canonical path
        try {
            auto canonical = std::filesystem::canonical(file_path);
            auto hash = std::hash<std::string>{}(canonical.string());
            app_id = "org.pixview.f" + std::to_string(hash);
        } catch (...) {
            // File doesn't exist yet — non-unique fallback
            flags |= Gio::Application::Flags::NON_UNIQUE;
        }
    } else {
        // No file specified — non-unique
        flags |= Gio::Application::Flags::NON_UNIQUE;
    }

    auto app = Gtk::Application::create(app_id, flags);

    std::unique_ptr<AppWindow> window;

    app->signal_activate().connect([&]() {
        if (!window) {
            window = std::make_unique<AppWindow>();
            app->add_window(*window);
            window->show();
        }
        if (window) window->present();
    });

    app->signal_open().connect([&](const Gio::Application::type_vec_files& files,
                                    const Glib::ustring& /*hint*/) {
        // First file goes to this instance's window
        app->activate();
        if (!files.empty() && window) {
            window->open_file(files[0]->get_path());
        }
        // Additional files → spawn separate pixview instances
        for (size_t i = 1; i < files.size(); ++i) {
            auto path = files[i]->get_path();
            if (!path.empty()) {
                Glib::spawn_command_line_async("pixview \"" + path + "\"");
            }
        }
    });

    return app->run(argc, argv);
}
