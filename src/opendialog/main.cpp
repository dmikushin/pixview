#include <gtkmm.h>
#include <iostream>
#include <memory>
#include "dialog_window.hpp"

int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create("org.pixview.dialog");

    std::string start_dir = ".";
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') { start_dir = argv[i]; break; }
    }

    int result = 1;
    std::string selected;
    std::unique_ptr<DialogWindow> window;

    app->signal_activate().connect([&]() {
        if (!window) {
            window = std::make_unique<DialogWindow>(start_dir);
            app->add_window(*window);
            window->signal_file_selected().connect([&](const std::string& path) {
                selected = path;
                result = 0;
            });
            window->show();
        }
    });

    app->run(1, argv);

    if (result == 0)
        std::cout << selected << std::endl;
    return result;
}
