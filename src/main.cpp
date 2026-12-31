// Kizami 005 — Qt 6 / QTermWidget 6 / Linux / C++17
#include <QtWidgets>
#include <qtermwidget6/qtermwidget.h>

class TitleBar final : public QFrame {
protected:
    void mousePressEvent(QMouseEvent *event) override {
        auto *handle = window()->windowHandle();
        if (event->button() == Qt::LeftButton && handle && handle->startSystemMove())
            return;
        QFrame::mousePressEvent(event);
    }
};

// Animate only the selection marker. The actual shell switches immediately.
class SessionTabs final : public QTabBar {
    QVariantAnimation slide;
    QRect marker;
    QColor ink;
    int selected = -1;
    bool pending = false;

    QRect target() const {
        QRect r = tabRect(currentIndex());
        return QRect(r.left(), height() - 2, r.width(), 2);
    }

    void sync() {
        if (currentIndex() < 0) {
            slide.stop();
            marker = {};
            selected = -1;
            update();
            return;
        }
        const QRect end = target();
        const bool changed = selected != currentIndex();
        selected = currentIndex();
        slide.stop();
        if (!changed || !isVisible() || marker.isEmpty() ||
            qEnvironmentVariableIntValue("KIZAMI_REDUCED_MOTION") != 0) {
            marker = end;
            update();
            return;
        }
        slide.setStartValue(marker);
        slide.setEndValue(end);
        slide.start();
    }

    // Let Qt finish laying out renamed tabs and scroll buttons first.
    void scheduleSync() {
        if (pending) return;
        pending = true;
        QTimer::singleShot(0, this, [this] {
            pending = false;
            if (slide.state() == QAbstractAnimation::Running &&
                selected == currentIndex() && slide.endValue().toRect() == target())
                return;
            sync();
        });
    }
protected:
    void tabLayoutChange() override {
        QTabBar::tabLayoutChange();
        scheduleSync();
    }
    void paintEvent(QPaintEvent *event) override {
        QTabBar::paintEvent(event);
        if (currentIndex() < 0) return;
        QPainter p(this);
        p.fillRect(slide.state() == QAbstractAnimation::Running ? marker : target(), ink);
    }
public:
    SessionTabs() {
        setDrawBase(false);
        slide.setDuration(160);
        slide.setEasingCurve(QEasingCurve::OutCubic);
        connect(&slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            marker = v.toRect();
            update();
        });
        connect(this, &QTabBar::currentChanged, this, [this](int){ scheduleSync(); });
    }
    void setAccent(const QColor &color) { ink = color; update(); }
    void refreshMarker() { scheduleSync(); }
};

class Kizami final : public QMainWindow {
    SessionTabs *tabs = new SessionTabs;
    QStackedWidget *pages = new QStackedWidget;
    QLabel *counter = new QLabel;
    bool closing = false;

    QTermWidget *current() const {
        return static_cast<QTermWidget *>(pages->currentWidget());
    }

    static QString number(int index) {
        return QString("%1").arg(index + 1, 2, 10, QChar('0'));
    }

    // Fish may not emit OSC 7 with --no-config. Read the local shell's
    // directory directly in that case, without running commands in it.
    static QString directory(QTermWidget *term) {
        if (!term) return QDir::currentPath();
        const auto pid = term->getShellPID();
        if (pid > 0) {
            const auto path = QFileInfo(QString("/proc/%1/cwd").arg(pid)).symLinkTarget();
            if (!path.isEmpty() && QDir(path).exists()) return path;
        }
        return term->property("folder").toString();
    }

    void label(int i, const QString &path) {
        if (i < 0 || i >= tabs->count() || path.isEmpty()) return;
        pages->widget(i)->setProperty("folder", path);
        auto name = path == QDir::homePath() ? QString("HOME") : QDir(path).dirName();
        if (name.isEmpty()) name = "/";
        name.replace(QRegularExpression("[\\x00-\\x1f]"), "?");
        name.replace("&", "&&");
        tabs->setTabText(i, number(i) + " / " + name.toUpper());
        tabs->setTabToolTip(i, Qt::convertFromPlainText(path));
    }

    void activate(int i) {
        if (i < 0 || i >= pages->count()) return;
        pages->setCurrentIndex(i);
        counter->setText("SESSION " + number(i));
        current()->setFocus();
    }

    // Signal blocking keeps tab and page indices paired during removal.
    void removeSession(QTermWidget *term) {
        int i = pages->indexOf(term);
        if (closing || i < 0) return;
        {
            QSignalBlocker guard(tabs);
            tabs->removeTab(i);
            tabs->refreshMarker();
            pages->removeWidget(term);
        }
        term->deleteLater();
        if (!tabs->count()) {
            close();
            return;
        }
        for (int j = i; j < pages->count(); ++j)
            label(j, pages->widget(j)->property("folder").toString());
        activate(tabs->currentIndex());
    }

    bool confirm(const QString &question) {
        return QMessageBox::question(this, "Kizami", question +
            "\nRunning commands may stop.", QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) == QMessageBox::Yes;
    }

    void requestClose(int i) {
        QPointer<QTermWidget> term = static_cast<QTermWidget *>(pages->widget(i));
        if (term && confirm("Close " + tabs->tabText(i) + "?") && term)
            removeSession(term);
    }

    void closeEvent(QCloseEvent *event) override {
        if (pages->count() && !confirm("Close all terminal sessions?")) {
            event->ignore();
            return;
        }
        closing = true;
        event->accept();
    }

    void openSession() {
        QString path = directory(current());
        if (path.isEmpty() || !QDir(path).exists()) path = QDir::homePath();
        auto *term = new QTermWidget(0, pages);
        term->setWorkingDirectory(path);
        term->setShellProgram("/usr/bin/fish");
        if (!qEnvironmentVariableIsEmpty("KIZAMI_STARTUP"))
            term->setArgs(QStringList{"--no-config", "-C", "source \"$KIZAMI_STARTUP\""});
        QFont font("DotMatrix Mono", 12);
        font.setStyleHint(QFont::Monospace);
        font.setFixedPitch(true);
        term->setTerminalFont(font);
        term->setColorScheme("Linux");
        term->setMargin(18);
        term->setTerminalSizeHint(false);
        term->setTerminalOpacity(1.0);
        term->setKeyboardCursorShape(Konsole::Emulation::KeyboardCursorShape::IBeamCursor);
        term->setBlinkingCursor(true);

        const int i = pages->addWidget(term);
        tabs->addTab("Terminal");
        auto *dismiss = new QPushButton("×", tabs);
        dismiss->setFixedSize(18, 18);
        dismiss->setFocusPolicy(Qt::NoFocus);
        dismiss->setAccessibleName("Close tab");
        dismiss->setToolTip("Close tab");
        dismiss->setStyleSheet(
            "QPushButton {background: transparent; color: #a59f97; border: none; font-size: 14px;}"
            "QPushButton:hover {background: #39393c; color: #fff8eb; border-radius: 3px;}");
        tabs->setTabButton(i, QTabBar::RightSide, dismiss);
        connect(dismiss, &QPushButton::clicked, term, [this, term] {
            requestClose(pages->indexOf(term));
        });
        label(i, path);
        tabs->refreshMarker();
        connect(term, &QTermWidget::currentDirectoryChanged, this,
                [this, term](const QString &dir) {
            if (QDir::isAbsolutePath(dir)) label(pages->indexOf(term), dir);
        });
        connect(term, &QTermWidget::finished, this, [this, term] {
            removeSession(term);
        });
        tabs->setCurrentIndex(i);
        term->startShellProgram();
        activate(i);
    }

public:
    Kizami() {
        setWindowTitle("Kizami");
        setWindowFlag(Qt::FramelessWindowHint);
        resize(1100, 700);
        auto accent = qEnvironmentVariable("KOKEI_ACCENT", "dedede");
        if (!accent.startsWith('#')) accent.prepend('#');
        accent = QColor(accent).isValid() ? QColor(accent).name() : QString("#dedede");
        auto *root = new QWidget;
        setCentralWidget(root);
        auto *layout = new QVBoxLayout(root);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);
        auto *bar = new TitleBar;
        bar->setFixedHeight(38);
        auto *row = new QHBoxLayout(bar);
        row->setContentsMargins(14,0,6,0);
        row->setSpacing(5);
        layout->addWidget(bar);
        layout->addWidget(pages, 1);
        auto *bottom = new QFrame;
        bottom->setFixedHeight(26);
        layout->addWidget(bottom);
        auto *status = new QHBoxLayout(bottom);
        status->setContentsMargins(14,0,14,0);

        const auto style = QString(R"(
            QFrame { background: #19191b; color: #a59f97; font: 10pt "DotMatrix Mono"; }
            QLabel#ink { color: %1; }
            QTabBar::tab { border: none; color: #a59f97; padding: 8px 10px; border-bottom: 2px solid transparent; }
            QTabBar::tab:selected { background: #28282a; color: %1; border-bottom-color: transparent; }
            QPushButton { background: transparent; border: none; color: #dedede; font-size: 16px; }
            QPushButton:hover { background: #353538; color: %1; }
        )").arg(accent);
        bar->setStyleSheet(style);
        bottom->setStyleSheet(style);
        auto ink = [](QString text) {
            auto *item = new QLabel(text);
            item->setTextFormat(Qt::PlainText);
            item->setObjectName("ink");
            item->setAttribute(Qt::WA_TransparentForMouseEvents);
            return item;
        };
        row->addWidget(ink("K I Z A M I  "));
        tabs->setFont(QFont("DotMatrix Mono", 10));
        tabs->setExpanding(false);
        tabs->setUsesScrollButtons(true);
        tabs->setAccent(QColor(accent));
        tabs->setElideMode(Qt::ElideRight);
        tabs->setMinimumWidth(90);
        tabs->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        row->addWidget(tabs);
        auto button = [&](QString text, QString tip, auto fn) {
            auto *b = new QPushButton(text);
            b->setFixedSize(30,28);
            b->setToolTip(tip);
            b->setFocusPolicy(Qt::NoFocus);
            row->addWidget(b);
            connect(b, &QPushButton::clicked, this, fn);
        };
        button("+", "New tab (Ctrl+Shift+T)", [this]{ openSession(); });
        row->addStretch();
        row->addWidget(ink("● " + qEnvironmentVariable("KOKEI_STOCK","Carbon").toUpper()));
        button("−", "Minimise", [this]{ showMinimized(); });
        button("□", "Maximise or restore", [this]{ isMaximized() ? showNormal() : showMaximized(); });
        button("×", "Close window", [this]{ close(); });
        status->addWidget(ink("● FISH"));
        status->addStretch();
        status->addWidget(new QLabel("刻み / KIZAMI"));
        status->addStretch();
        status->addWidget(counter);

        connect(tabs, &QTabBar::currentChanged, this, &Kizami::activate);

        auto key = [this](QString sequence, auto fn) {
            auto *shortcut = new QShortcut(QKeySequence(sequence), this);
            connect(shortcut, &QShortcut::activated, this, fn);
        };
        key("Ctrl+Shift+T", [this]{ openSession(); });
        key("Ctrl+Shift+W", [this]{ requestClose(tabs->currentIndex()); });
        auto cycle = [this](int step) {
            int n = tabs->count();
            if (n) tabs->setCurrentIndex((tabs->currentIndex()+step+n)%n);
        };
        key("Ctrl+Tab", [cycle]{ cycle(1); });
        key("Ctrl+Shift+Tab", [cycle]{ cycle(-1); });
        key("Ctrl+Shift+C", [this]{ if (current()) current()->copyClipboard(); });
        key("Ctrl+Shift+V", [this]{ if (current()) current()->pasteClipboard(); });
        openSession();
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this] {
            auto *term = current();
            if (!term || !isActiveWindow()) return;
            auto dir = directory(term);
            if (dir != term->property("folder").toString()) label(pages->currentIndex(), dir);
        });
        timer->start(750);
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Kizami");
    app.setApplicationVersion("0.1.0");
    qputenv("TERM_PROGRAM", "Kizami");
    qputenv("TERM_PROGRAM_VERSION", "0.1.0");
    qunsetenv("KIZAMI_STARTUP");
    const QString script = QDir::homePath() + "/Projects/Kizami/config/kokei.fish";
    if (!qEnvironmentVariableIsEmpty("KOKEI_ROOT") && QFileInfo(script).isReadable())
        qputenv("KIZAMI_STARTUP", QFile::encodeName(script));
    Kizami window;
    window.show();
    return app.exec();
}
