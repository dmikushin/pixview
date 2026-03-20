#include <gtkmm.h>
#include <iostream>
#include <memory>
#include "dialog_window.hpp"

int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create("org.pixview.dialog");

    bool save_mode = false, dir_mode = false, multi_mode = false;
    std::string initial_filename, start_dir = ".";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--save") save_mode = true;
        else if (arg == "--directory") dir_mode = true;
        else if (arg == "--multiple") multi_mode = true;
        else if (arg == "--filename" && i + 1 < argc) initial_filename = argv[++i];
        else if (arg[0] != '-') start_dir = arg;
    }

    int result = 1;
    std::string selected;
    std::unique_ptr<DialogWindow> window;

    app->signal_activate().connect([&]() {
        if (!window) {
            window = std::make_unique<DialogWindow>(
                start_dir, save_mode, dir_mode, multi_mode, initial_filename);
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
