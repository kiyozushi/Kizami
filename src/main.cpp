#include <QApplication>
#include <QMainWindow>
#include <QFont>
#include <qtermwidget6/qtermwidget.h>
#include <QStringList>
#include <QDir>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    app.setApplicationName("Kizami");
    app.setApplicationVersion("0.1.0");

    QMainWindow window;

    window.setWindowTitle("Kizami / Prototype 001");
    window.resize(1100, 700);

    auto *terminal = new QTermWidget(0, &window);

terminal->setShellProgram("/usr/bin/fish");

    if (!qEnvironmentVariableIsEmpty("KOKEI_ROOT")) {
        QString script = QDir::homePath()
            + "/Projects/Kizami/config/kokei.fish";

        terminal->setArgs(QStringList{
            "--no-config",
            "-C",
            "source \"" + script + "\""
        });
    }
    terminal->setTerminalFont(QFont("DotMatrix Mono", 12));
    terminal->setColorScheme("Linux");
    terminal->setMargin(14);
    terminal->setTerminalSizeHint(false);
    terminal->setTerminalOpacity(1.0);
    terminal->setBlinkingCursor(true);

    window.setCentralWidget(terminal);

    qputenv("TERM_PROGRAM", "Kizami");
    qputenv("TERM_PROGRAM_VERSION", "0.1.0");

    terminal->startShellProgram();

    window.show();

    return app.exec();
}
