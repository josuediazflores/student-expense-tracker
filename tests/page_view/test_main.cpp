// Page view tests need a QApplication. CTest runs them with QT_QPA_PLATFORM=offscreen.
#define DOCTEST_CONFIG_IMPLEMENT
#include "doctest.h"

#include <QApplication>

int main(int argc, char *argv[]) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    doctest::Context tests(argc, argv);
    return tests.run();
}
