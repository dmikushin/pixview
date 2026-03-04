#include <gtkmm.h>
#include <memory>
#include "app_window.hpp"

int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create("org.pixview.app",
                                         Gio::Application::Flags::HANDLES_OPEN);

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
