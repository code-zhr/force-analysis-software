#include "mainwindow.h"
#include "test_support.h"
#include <QApplication>
#include <QPushButton>
#include <iostream>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    try {
        MainWindow window;
        window.show();
        app.processEvents();
        CHECK(window.isVisible());
        CHECK(window.windowTitle().contains("0.8.4"));
        const auto buttons = window.findChildren<QPushButton *>();
        CHECK(buttons.size() == 8);
        int enabled = 0;
        for (const auto *button : buttons) if (button->isEnabled()) ++enabled;
        CHECK(enabled == 1); // Only open-image is enabled before an image is loaded.
        window.close();
        std::cout << "PASS: Qt window starts with expected initial controls\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
