#include <QApplication>
#include <QMainWindow>
#include <QFont>
#include <QStringList>
#include <QDir>
#include <QFileInfo>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QWindow>
#include <QColor>

#include <qtermwidget6/qtermwidget.h>

class TitleBar : public QWidget
{
public:
    explicit TitleBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            if (auto *handle = window()->windowHandle()) {
                handle->startSystemMove();
            }
        }

        QWidget::mousePressEvent(event);
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    app.setApplicationName("Kizami");
    app.setApplicationVersion("0.1.0");

    qputenv("TERM_PROGRAM", "Kizami");
    qputenv("TERM_PROGRAM_VERSION", "0.1.0");

    // Read the active Kokei palette.
    QString accent = qEnvironmentVariable(
        "KOKEI_ACCENT", "dedede"
    );

    if (!accent.startsWith("#")) {
        accent.prepend("#");
    }

    if (!QColor(accent).isValid()) {
        accent = "#dedede";
    }

    QString stock = qEnvironmentVariable(
        "KOKEI_STOCK", "Carbon"
    );

    // Create the main window.
    QMainWindow window;

    window.setWindowTitle("Kizami");
    window.setWindowFlag(Qt::FramelessWindowHint);
    window.resize(1100, 700);

    // Main application container.
    auto *root = new QWidget(&window);

    root->setStyleSheet(
        "background-color: #101012;"
        "color: #fff8eb;"
    );

    auto *layout = new QVBoxLayout(root);

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Custom title bar.
    auto *titleBar = new TitleBar(root);

    titleBar->setFixedHeight(38);
    titleBar->setStyleSheet(
        "background-color: #19191b;"
    );

    auto *titleLayout = new QHBoxLayout(titleBar);

    titleLayout->setContentsMargins(14, 0, 8, 0);
    titleLayout->setSpacing(12);

    auto *brand = new QLabel("K I Z A M I");

    brand->setFont(QFont("DotMatrix Mono", 11));
    brand->setStyleSheet(
        "color: " + accent + ";"
    );

    brand->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *session = new QLabel("01 / TERMINAL");

    session->setFont(QFont("DotMatrix Mono", 10));
    session->setStyleSheet(
        "background-color: #28282a;"
        "color: " + accent + ";"
        "padding: 6px 14px;"
        "border-bottom: 2px solid " + accent + ";"
    );

    auto *stockLabel = new QLabel(
        "● " + stock.toUpper()
    );

    stockLabel->setFont(QFont("DotMatrix Mono", 10));
    stockLabel->setStyleSheet(
        "color: " + accent + ";"
    );

    stockLabel->setAttribute(
        Qt::WA_TransparentForMouseEvents
    );

    // Window controls.
    auto *minimize = new QPushButton("−");
    auto *maximize = new QPushButton("□");
    auto *close = new QPushButton("×");

    for (auto *button : {minimize, maximize, close}) {
        button->setFixedSize(30, 28);

        button->setStyleSheet(
            "QPushButton {"
            "background: transparent;"
            "border: none;"
            "color: #a59f97;"
            "font-size: 16px;"
            "}"
            "QPushButton:hover {"
            "background: #303032;"
            "color: #fff8eb;"
            "}"
        );
    }

    QObject::connect(
        minimize, &QPushButton::clicked,
        &window, &QWidget::showMinimized
    );

    QObject::connect(
        maximize, &QPushButton::clicked,
        &window, [&window]() {
            if (window.isMaximized()) {
                window.showNormal();
            } else {
                window.showMaximized();
            }
        }
    );

    QObject::connect(
        close, &QPushButton::clicked,
        &window, &QWidget::close
    );

    titleLayout->addWidget(brand);
    titleLayout->addWidget(session);
    titleLayout->addStretch();
    titleLayout->addWidget(stockLabel);
    titleLayout->addWidget(minimize);
    titleLayout->addWidget(maximize);
    titleLayout->addWidget(close);

    layout->addWidget(titleBar);

    // Terminal engine.
    auto *terminal = new QTermWidget(0, root);

    terminal->setShellProgram("/usr/bin/fish");

    if (!qEnvironmentVariableIsEmpty("KOKEI_ROOT")) {
        QString script = QDir::homePath()
            + "/Projects/Kizami/config/kokei.fish";

        if (QFileInfo::exists(script)) {
            terminal->setArgs(QStringList{
                "--no-config",
                "-C",
                "source \"" + script + "\""
            });
        }
    }

    QFont terminalFont("DotMatrix Mono", 12);

    terminalFont.setStyleHint(QFont::Monospace);
    terminalFont.setFixedPitch(true);

    terminal->setTerminalFont(terminalFont);
    terminal->setColorScheme("Linux");
    terminal->setMargin(18);
    terminal->setTerminalSizeHint(false);
    terminal->setTerminalOpacity(1.0);
    terminal->setBlinkingCursor(true);

    layout->addWidget(terminal, 1);

    // Bottom status bar.
    auto *statusBar = new QWidget(root);

    statusBar->setFixedHeight(26);
    statusBar->setStyleSheet(
        "background-color: #19191b;"
    );

    auto *statusLayout = new QHBoxLayout(statusBar);

    statusLayout->setContentsMargins(14, 0, 14, 0);

    auto *shellLabel = new QLabel("● FISH");
    auto *identity = new QLabel("刻み / KIZAMI");
    auto *sessionLabel = new QLabel("SESSION 01");

    shellLabel->setStyleSheet("color: " + accent + ";");
    identity->setStyleSheet("color: #777777;");
    sessionLabel->setStyleSheet("color: #a59f97;");

    for (auto *label : {
        shellLabel, identity, sessionLabel
    }) {
        label->setFont(QFont("DotMatrix Mono", 9));
    }

    statusLayout->addWidget(shellLabel);
    statusLayout->addStretch();
    statusLayout->addWidget(identity);
    statusLayout->addStretch();
    statusLayout->addWidget(sessionLabel);

    layout->addWidget(statusBar);

    window.setCentralWidget(root);

    terminal->startShellProgram();

    window.show();
    terminal->setFocus();

    return app.exec();
}