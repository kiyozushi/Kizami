// Kizami 006 — Qt 6 / QTermWidget 6 / Linux / C++17
#include <QtWidgets>
#include <QScopedValueRollback>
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

// Each tab owns a stable, one-child root. Every split below it is binary.
// Moving an existing pane into a splitter leaves its PTY and scrollback intact.
struct Pane final : QFrame {
    QTermWidget *term;
    Pane() : term(new QTermWidget(0, this)) {
        setObjectName("pane");
        auto *box = new QVBoxLayout(this);
        box->setContentsMargins(0,0,0,0);
        box->addWidget(term);
        setMinimumSize(150, 85);
        setFocusProxy(term);
    }
};

struct Session final : QSplitter {
    QList<Pane *> leaves;
    Pane *active = nullptr;
    Session() { setChildrenCollapsible(false); }
};

class Kizami final : public QMainWindow {
    SessionTabs *tabs = new SessionTabs;
    QStackedWidget *pages = new QStackedWidget;
    QLabel *counter = new QLabel;
    bool closing = false;

    QString accent;
    bool editing = false;

    Session *page(int i) const {
        return static_cast<Session *>(pages->widget(i));
    }
    Session *selected() const {
        return static_cast<Session *>(pages->currentWidget());
    }
    QTermWidget *current() const {
        auto *s = selected();
        return s && s->active ? s->active->term : nullptr;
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

    void refresh(Session *s) {
        int i = pages->indexOf(s);
        if (i < 0 || !s->active) return;
        auto *term = s->active->term;
        label(i, term->property("folder").toString());
        for (auto *p : s->leaves) {
            const QString edge = s->leaves.size() == 1 ? "transparent"
                : p == s->active ? accent : "#262629";
            const auto style = "QFrame#pane { border: 1px solid " + edge + "; }";
            if (p->styleSheet() != style) p->setStyleSheet(style);
        }
        if (s == selected()) {
            QString text = "SESSION " + number(i);
            if (s->leaves.size() > 1)
                text += QString("   PANE %1/%2").arg(s->leaves.indexOf(s->active)+1)
                                               .arg(s->leaves.size());
            counter->setText(text);
        }
    }

    void activate(int i) {
        if (i < 0 || i >= pages->count()) return;
        QScopedValueRollback<bool> lock(editing, true);
        pages->setCurrentIndex(i);
        refresh(page(i));
        if (current()) current()->setFocus();
    }

    void cyclePane(int delta) {
        auto *s = selected();
        if (!s || s->leaves.isEmpty()) return;
        int n = s->leaves.size();
        s->active = s->leaves.at((s->leaves.indexOf(s->active) + delta + n) % n);
        refresh(s);
        s->active->term->setFocus();
    }

    void removeSession(Session *s) {
        int i = pages->indexOf(s);
        if (closing || i < 0) return;
        QScopedValueRollback<bool> lock(editing, true);
        {
            QSignalBlocker guard(tabs);
            tabs->removeTab(i);
            tabs->refreshMarker();
            pages->removeWidget(s);
        }
        s->deleteLater();
        if (!tabs->count()) { close(); return; }
        for (int j = i; j < pages->count(); ++j) refresh(page(j));
        activate(tabs->currentIndex());
    }

    // Promote the entire surviving subtree, even if it has more splits.
    void removePane(Session *s, Pane *p) {
        if (closing || pages->indexOf(s) < 0 || !s->leaves.contains(p)) return;
        if (s->leaves.size() == 1) { removeSession(s); return; }
        QScopedValueRollback<bool> lock(editing, true);
        auto *pair = static_cast<QSplitter *>(p->parentWidget());
        auto *parent = static_cast<QSplitter *>(pair->parentWidget());
        const int position = parent->indexOf(pair);
        auto *other = pair->widget(1 - pair->indexOf(p));
        const bool refocus = s->active == p;
        if (refocus) {
            for (auto *candidate : s->leaves)
                if (other == candidate || other->isAncestorOf(candidate)) {
                    s->active = candidate;
                    break;
                }
        }
        s->leaves.removeOne(p);
        other->setParent(nullptr);
        parent->replaceWidget(position, other);
        other->show();
        pair->hide();
        pair->deleteLater();
        refresh(s);
        if (s == selected() && refocus) s->active->term->setFocus();
    }

    bool confirm(const QString &question) {
        return QMessageBox::question(this, "Kizami", question +
            "\nRunning commands may stop.", QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) == QMessageBox::Yes;
    }

    void requestClose(int i) {
        if (i < 0 || i >= pages->count()) return;
        QPointer<Session> s = page(i);
        if (confirm(QString("Close tab %1 and all its panes?").arg(number(i))) && s)
            removeSession(s);
        else if (current()) current()->setFocus();
    }

    void closeFocused() {
        QPointer<Session> s = selected();
        if (!s) return;
        QPointer<Pane> p = s->active;
        if (confirm("Close the focused pane?") && s && p) removePane(s, p);
        if (current()) current()->setFocus();
    }

    void closeEvent(QCloseEvent *event) override {
        if (pages->count() && !confirm("Close all terminal sessions?")) {
            event->ignore();
            return;
        }
        closing = true;
        event->accept();
    }

    Pane *makePane(Session *s) {
        QString path = directory(current());
        if (path.isEmpty() || !QDir(path).exists()) path = QDir::homePath();
        auto *p = new Pane;
        auto *term = p->term;
        term->setProperty("folder", path);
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

        connect(term, &QTermWidget::currentDirectoryChanged, p,
                [this, s, p](const QString &dir) {
            if (!QDir::isAbsolutePath(dir)) return;
            p->term->setProperty("folder", dir);
            if (s->active == p) label(pages->indexOf(s), dir);
        });
        // Queue teardown so the terminal can finish handling its child exit.
        connect(term, &QTermWidget::finished, p, [this, s, p] {
            removePane(s, p);
        }, Qt::QueuedConnection);
        return p;
    }

    void splitPane(Qt::Orientation direction) {
        auto *s = selected();
        if (!s || !s->active || editing) return;
        QScopedValueRollback<bool> lock(editing, true);
        auto *old = s->active;
        auto *parent = static_cast<QSplitter *>(old->parentWidget());
        auto *pair = new QSplitter(direction);
        pair->setChildrenCollapsible(false);
        pair->setHandleWidth(5);
        pair->setStyleSheet("QSplitter::handle { background: #2a2a2d; }"
                            "QSplitter::handle:hover { background: " + accent + "; }");
        auto *fresh = makePane(s);
        parent->replaceWidget(parent->indexOf(old), pair);
        pair->addWidget(old);
        pair->addWidget(fresh);
        pair->setStretchFactor(0, 1);
        pair->setStretchFactor(1, 1);
        pair->setSizes({1000, 1000});
        s->leaves.insert(s->leaves.indexOf(old)+1, fresh);
        s->active = fresh;
        pair->show();
        old->show();
        fresh->show();
        refresh(s);
        fresh->term->startShellProgram();
        fresh->term->setFocus();
    }

    void openSession() {
        QScopedValueRollback<bool> lock(editing, true);
        auto *s = new Session;
        auto *p = makePane(s);
        s->active = p;
        s->leaves.append(p);
        s->addWidget(p);
        const int i = pages->addWidget(s);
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
        connect(dismiss, &QPushButton::clicked, s, [this, s] {
            requestClose(pages->indexOf(s));
        });
        refresh(s);
        tabs->refreshMarker();
        tabs->setCurrentIndex(i);
        p->term->startShellProgram();
        activate(i);
    }

public:
    Kizami() {
        setWindowTitle("Kizami");
        setWindowFlag(Qt::FramelessWindowHint);
        resize(1100, 700);
        accent = qEnvironmentVariable("KOKEI_ACCENT", "dedede");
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
        button("◫", "Split right (Ctrl+Shift+D)", [this]{ splitPane(Qt::Horizontal); });
        button("⊟", "Split below (Ctrl+Shift+E)", [this]{ splitPane(Qt::Vertical); });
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
        key("Ctrl+Shift+W", [this]{ closeFocused(); });
        key("Ctrl+Shift+D", [this]{ splitPane(Qt::Horizontal); });
        key("Ctrl+Shift+E", [this]{ splitPane(Qt::Vertical); });
        key("Ctrl+Shift+Right", [this]{ cyclePane(1); });
        key("Ctrl+Shift+Left", [this]{ cyclePane(-1); });
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
            if (editing || closing || !now) return;
            auto *s = selected();
            if (!s) return;
            for (auto *p : s->leaves) {
                if (p == now || p->isAncestorOf(now)) {
                    if (s->active != p) { s->active = p; refresh(s); }
                    break;
                }
            }
        });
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
            if (!dir.isEmpty() && dir != term->property("folder").toString()) {
                term->setProperty("folder", dir);
                label(pages->currentIndex(), dir);
            }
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
