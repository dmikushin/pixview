#include <gtkmm.h>
#include "app_window.hpp"

int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create("org.pixview.app",
                                         Gio::Application::Flags::HANDLES_OPEN);

    AppWindow* window = nullptr;

    app->signal_activate().connect([&]() {
        if (!window) {
            window = new AppWindow();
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
