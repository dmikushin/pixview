#include <gtkmm.h>
#include <cstdlib>
#include <filesystem>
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
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--singleton") { singleton = true; break; }
    }

    auto flags = Gio::Application::Flags::HANDLES_OPEN;
    if (!singleton)
        flags |= Gio::Application::Flags::NON_UNIQUE;

    auto app = Gtk::Application::create("org.pixview.app", flags);

    std::unique_ptr<AppWindow> window;

    app->signal_activate().connect([&]() {
        if (!window) {
            window = std::make_unique<AppWindow>();
            app->add_window(*window);
            window->show();
        }
    });

    app->signal_open().connect([&](const Gio::Application::type_vec_files& files,
                                    const Glib::ustring& /*hint*/) {
        app->activate();
        if (!files.empty() && window) {
            window->open_file(files[0]->get_path());
        }
    });

    return app->run(argc, argv);
}
