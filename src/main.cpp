// Kizami 013 — Qt 6 / QTermWidget 6 / Linux / C++17
#include <QtWidgets>
#include <pwd.h>
#include "shell.hpp"

static QString monoFamily(const QString &preferred = QStringLiteral("DotMatrix Mono")) {
    if (QFontDatabase::families().contains(preferred) && QFontDatabase::isFixedPitch(preferred))
        return preferred;
    return QFontInfo(QFontDatabase::systemFont(QFontDatabase::FixedFont)).family();
}
#include <QScopedValueRollback>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <qtermwidget6/qtermwidget.h>

// Preserve QCheckBox keyboard navigation, accessible state and toggled signals.
class StudioSwitch final : public QCheckBox {
    QVariantAnimation travel;
    qreal position=0;
public:
    explicit StudioSwitch(const QString &name) : QCheckBox(name) {
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setFixedHeight(29);
        travel.setEasingCurve(QEasingCurve::OutCubic);
        connect(&travel,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){
            position=v.toReal(); update();
        });
        connect(this,&QCheckBox::toggled,this,[this](bool on){
            travel.stop();
            const qreal end=on ? 1.0 : 0.0;
            if (!isVisible() || qEnvironmentVariableIntValue("KIZAMI_REDUCED_MOTION")
                || objectName()=="motion") {
                position=end; update(); return;
            }
            travel.setDuration(qMax(1,qRound(145*qAbs(end-position))));
            travel.setStartValue(position);
            travel.setEndValue(end);
            travel.start();
        });
    }
    bool hitButton(const QPoint &pt) const override { return rect().contains(pt); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) p.setOpacity(0.5);
        QColor ink(property("accent").toString());
        if (!ink.isValid()) ink=QColor("#dedede");
        p.setPen(QColor("#eeeae3"));
        p.drawText(rect().adjusted(0,0,-52,0),Qt::AlignLeft|Qt::AlignVCenter,
                   fontMetrics().elidedText(text(),Qt::ElideRight,width()-54));
        // Reserve four pixels above and below for the antialiased focus ring.
        const qreal h=qBound(10.0,height()-8.0,19.0);
        const qreal r=h/2.0;
        const QRectF track(width()-42,(height()-h)/2.0,37,h);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked()?ink:QColor(underMouse()?"#56565d":"#414148"));
        p.drawRoundedRect(track,r,r);
        p.setBrush(isChecked()?QColor("#111114"):QColor("#efede7"));
        const qreal knob=r*0.675;
        p.drawEllipse(QPointF(track.x()+r+(track.width()-h)*position,track.center().y()),knob,knob);
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush); p.setPen(ink);
            p.drawRoundedRect(track.adjusted(-2,-2,2,2),r+2,r+2);
        }
    }
};

static QIcon swatch(QColor color) {
    QPixmap dot(32,32);
    dot.fill(Qt::transparent);
    QPainter brush(&dot);
    brush.setRenderHint(QPainter::Antialiasing);
    brush.setPen(QPen(QColor("#88888e"),1));
    brush.setBrush(color);
    brush.drawEllipse(QRectF(3,3,26,26));
    brush.end();
    dot.setDevicePixelRatio(2);
    return QIcon(dot);
}

// Keep one frame and chevron for both editable and fixed choices.
static void paintSelector(QPainter &p, QComboBox *box) {
    p.setRenderHint(QPainter::Antialiasing);
    QColor edge(box->property("accent").toString());
    if (!edge.isValid()) edge=QColor("#dedede");
    const bool focus=box->hasFocus() || box->underMouse() ||
                     (box->lineEdit() && box->lineEdit()->hasFocus());
    p.setPen(focus ? edge : QColor("#393940"));
    p.setBrush(QColor("#26262b"));
    p.drawRoundedRect(QRectF(box->rect()).adjusted(1,1,-1,-1),5,5);
    const int x=box->width()-16, y=box->height()/2;
    p.setPen(QPen(edge,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawLine(x-4,y-2,x,y+2);
    p.drawLine(x,y+2,x+4,y-2);
}

class StudioFontChoice final : public QFontComboBox {
public:
    StudioFontChoice() {
        setObjectName("fontChoice");
        setEditable(true);
        setFixedHeight(34);
        setMaxVisibleItems(9);
        setCursor(Qt::PointingHandCursor);
        lineEdit()->setFrame(false);
        lineEdit()->setCursor(Qt::IBeamCursor);
        lineEdit()->setTextMargins(0,0,0,0);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        paintSelector(painter,this);
        // The real child editor still handles text, caret and completion.
    }
    void wheelEvent(QWheelEvent *event) override {
        if (view()->isVisible()) QFontComboBox::wheelEvent(event);
        else event->ignore();
    }
};

class StudioChoice final : public QComboBox {
public:
    StudioChoice() {
        setView(new QListView);
        setFixedSize(157,34);
        setCursor(Qt::PointingHandCursor);
        setIconSize(QSize(16,16));
        setMaxVisibleItems(9);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        paintSelector(p,this);
        int left=10;
        const auto icon=itemIcon(currentIndex());
        if (!icon.isNull()) { icon.paint(&p,8,9,16,16); left=30; }
        p.setPen(QColor("#eeeae3"));
        p.drawText(rect().adjusted(left,0,-25,0),Qt::AlignLeft|Qt::AlignVCenter,currentText());
    }
    void wheelEvent(QWheelEvent *event) override {
        if (view()->isVisible()) QComboBox::wheelEvent(event);
        else event->ignore();
    }
};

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
    void setSpeed(int ms) { slide.setDuration(ms); }
    void setAccent(const QColor &color) { ink = color; update(); }
    void refreshMarker() { scheduleSync(); }
};

// Each tab owns a stable, one-child root. Every split below it is binary.
// Moving an existing pane into a splitter leaves its PTY and scrollback intact.
struct Pane final : QFrame {
    QTermWidget *term;
    QColor surround, outline;

    // QTermWidget compares cell backgrounds with Window before applying
    // opacity. Keep Window opaque RGB and pass alpha separately.
    QPointer<QWidget> display;
    void syncBackground() {
        if (!display || !surround.isValid()) return;
        QColor base = surround;
        base.setAlpha(255);
        auto pal = display->palette();
        if (pal.color(QPalette::Window) != base) {
            pal.setColor(QPalette::Window, base);
            display->setPalette(pal);
        }
    }
    void applyOpacity(int percent) {
        term->setTerminalOpacity(qBound(40,percent,100)/100.0);
        syncBackground();
        if (display) display->update();
        term->update();
        update();
    }

    // The display draws the centre. Only paint padding and the split outline.
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setClipRegion(QRegion(rect()).subtracted(QRegion(term->geometry())));
        painter.fillRect(rect(),surround);
        if (outline.isValid()) {
            painter.setPen(outline);
            painter.drawRect(rect().adjusted(0,0,-1,-1));
        }
    }
    QPointer<QScrollBar> scroll;
    QTimer settle;
    bool followOutput=true;
    const bool traceScroll=qEnvironmentVariableIsSet("KIZAMI_TRACE_SCROLL");

    bool eventFilter(QObject *obj,QEvent *event) override {
        if (obj == display && event->type()==QEvent::Wheel) {
            const auto *wheel=static_cast<QWheelEvent *>(event);
            if (wheel->angleDelta().y()>0 || wheel->pixelDelta().y()>0)
                followOutput=false;
        } else if (obj == display && event->type()==QEvent::KeyPress) {
            const auto *key=static_cast<QKeyEvent *>(event);
            if (key->modifiers() & Qt::ShiftModifier) {
                if (key->key()==Qt::Key_PageUp || key->key()==Qt::Key_Home
                    || key->key()==Qt::Key_Up) followOutput=false;
                if (key->key()==Qt::Key_End) followOutput=true;
            }
        }
        return QFrame::eventFilter(obj,event);
    }

    void followTail() {
        if (!followOutput || !display || !scroll || scroll->isSliderDown()) return;
        for (auto *edit : term->findChildren<QLineEdit *>())
            if (edit->isVisibleTo(term)) return;
        if (!term->selectedText().isEmpty()) return;
        const int before=scroll->value();
        // scrollToEnd moves the screen window but may leave the cached
        // character image unchanged. Fetch it again after a correction.
        if (before!=scroll->maximum()) {
            scroll->setValue(scroll->maximum());
            term->scrollToEnd();
            if (display->metaObject()->indexOfSlot("updateImage()")>=0)
                QMetaObject::invokeMethod(display,"updateImage",Qt::DirectConnection);
        }
        display->update();
        if (traceScroll)
            qInfo()<<"013c follow"<<before<<"->"<<scroll->value()<<"max"<<scroll->maximum();
    }

    Pane() : term(new QTermWidget(0, this)) {
        setObjectName("pane");
        for (auto *child : term->findChildren<QWidget *>()) {
            if (child->inherits("Konsole::TerminalDisplay")) {
                display = child;
                break;
            }
        }
        // Coalesce PTY bursts per pane. A command may finish after the
        // scrollbar range has stopped changing, including at the history cap.
        if (display) {
            scroll = display->findChild<QScrollBar *>();
            display->installEventFilter(this);
        }
        if (scroll) {
            // Screen updates can lag the PTY signal, particularly on the
            // first overflow. Recheck once the display publishes its range.
            connect(scroll, &QScrollBar::rangeChanged, this, [this](int,int) {
                if (followOutput) settle.start(0);
            });
            connect(scroll, &QScrollBar::actionTriggered, this, [this](int) {
                followOutput = scroll->sliderPosition() == scroll->maximum();
            });
            connect(scroll, &QScrollBar::sliderPressed, this, [this]{ followOutput=false; });
            connect(scroll, &QScrollBar::sliderReleased, this, [this]{
                followOutput=scroll->sliderPosition()==scroll->maximum();
            });
            connect(scroll, &QScrollBar::valueChanged, this, [this](int n){
                if (n == scroll->maximum()) followOutput=true;
            });
        }
        settle.setSingleShot(true);
        connect(&settle, &QTimer::timeout, this, &Pane::followTail);
        connect(term, &QTermWidget::receivedData, this, [this](const QString &){
            if (followOutput && !settle.isActive()) settle.start(45);
        });
        connect(term, &QTermWidget::termKeyPressed, this, [this](QKeyEvent *key) {
            if (!key) return;
            if (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter
                || (key->key()==Qt::Key_J && key->modifiers()==Qt::ControlModifier)
                || (!key->key() && (key->text().endsWith('\r') || key->text().endsWith('\n')))) {
                followOutput=true;
                term->scrollToEnd();
                settle.start(45);
            }
        });
        auto *box = new QVBoxLayout(this);
        box->setContentsMargins(18,18,18,18);
        box->addWidget(term);
        setMinimumSize(240, 140);
        setFocusProxy(term);
    }
};

struct Session final : QSplitter {
    QList<Pane *> leaves;
    Pane *active = nullptr;
    Session() { setFrameShape(QFrame::NoFrame); setChildrenCollapsible(false); }
};

class Kizami final : public QMainWindow {
    SessionTabs *tabs = new SessionTabs;
    QStackedWidget *pages = new QStackedWidget;
    QLabel *counter = new QLabel;
    bool closing = false;

    QString accent;
    bool editing = false;
    QSettings prefs{QSettings::IniFormat, QSettings::UserScope, "Kizami", "appearance"};
    QFrame *studio = nullptr;
    QLabel *studioRoll = nullptr;
    QLabel *saved = nullptr;
    QFontComboBox *family = nullptr;
    QSpinBox *points = nullptr, *history = nullptr;
    QSlider *inset = nullptr, *opacity = nullptr, *speed = nullptr;
    QComboBox *cursor = nullptr, *tint = nullptr;
    QCheckBox *ligatures = nullptr;
    QCheckBox *blink = nullptr, *bold = nullptr, *showStatus = nullptr, *reduced = nullptr;
    QCheckBox *minimal=nullptr;
    QCheckBox *askBeforeClose=nullptr;
    QCheckBox *askBeforePaste=nullptr;
    QPointer<QDialog> pendingClose;
    bool approvedWindowClose=false;
    QLineEdit *hexField=nullptr;
    QPushButton *pick=nullptr;
    QWidget *customRow=nullptr;
    QString customHex="#ff4937";
    QTimer flush;
    QVariantAnimation drawer;
    bool studioOpen = false, loading = false;
    bool envReduced = qEnvironmentVariableIntValue("KIZAMI_REDUCED_MOTION") != 0;
    qreal progress = 0;
    QString stockAccent;
    QString uiColor() const {
        return tint && tint->currentIndex()>0 ? tint->currentData().toString() : accent;
    }
    TitleBar *bar = new TitleBar;
    QFrame *bottom = new QFrame;
    QLabel *stock = nullptr;
    QString chrome;
    QVariantAnimation fade;
    QFileSystemWatcher files;
    QTimer debounce;
    QProcess reader;
    bool again = false;
    QStringList previous;
    QString rollScript;
    QTemporaryDir scratch;
    QString background = "#101012";
    QString scheme = "Linux";

    // Strip JSONC comments and trailing commas outside quoted strings only.
    static QByteArray cleanJson(QByteArray data) {
        bool quoted = false;
        int comma = -1;
        for (int i=0; i<data.size(); ++i) {
            const char c = data.at(i);
            if (quoted) {
                if (c=='\\') ++i;
                else if (c=='"') quoted=false;
                continue;
            }
            if (c=='/' && i+1<data.size()) {
                const char next=data.at(i+1);
                if (next=='/' || next=='*') {
                    int end = next=='/' ? data.indexOf('\n', i+2) : data.indexOf("*/", i+2);
                    if (end<0 && next=='*') return {};
                    if (end<0) end=data.size();
                    else if (next=='*') end+=2;
                    while (i<end) data[i++]=' ';
                    --i;
                    continue;
                }
            }
            if (c==' ' || c=='\t' || c=='\r' || c=='\n') continue;
            if ((c==']' || c=='}') && comma>=0) data[comma]=' ';
            comma=c==',' ? i : -1;
            quoted=c=='"';
        }
        return data;
    }

    bool prepareFetch() {
        QFile original(QDir(qEnvironmentVariable("KOKEI_ROOT")).filePath("terminal/fetch.jsonc"));
        if (!original.open(QIODevice::ReadOnly)) return false;
        auto config=QJsonDocument::fromJson(cleanJson(original.readAll())).object();
        auto modules=config.value("modules").toArray();
        bool found=false;
        for (int i=0; i<modules.size(); ++i) {
            const QJsonValue entry=modules.at(i);
            auto title=entry.toObject();
            const auto kind=entry.isString() ? entry.toString() : title.value("type").toString();
            if (kind.compare("title",Qt::CaseInsensitive)!=0) continue;
            title.insert("type","title");
            title.remove("colorUser");
            title.remove("colorAt");
            title.remove("colorHost");
            QJsonObject colors;
            for (const auto *part : {"user","at","host"})
                colors.insert(QString::fromLatin1(part),QStringLiteral("94"));
            title.insert("color",colors);
            modules.replace(i,title);
            found=true;
        }
        if (!found) return false;
        config.insert("modules",modules);
        const auto data=QJsonDocument(config).toJson();
        QSaveFile out(scratch.filePath("fetch.jsonc"));
        if (!out.open(QIODevice::WriteOnly) || out.write(data)!=data.size() || !out.commit())
            return false;
        return qputenv("KIZAMI_FETCH",QFile::encodeName(out.fileName()));
    }

    QString shellPath;
    QString initialDirectory;
    QStringList initialCommand;
    bool firstPane=true;
    QString startupFile;
    void prepareStartup() {
        if (qEnvironmentVariableIsEmpty("KOKEI_ROOT") ||
            QFileInfo(shellPath).fileName()!="fish" || !scratch.isValid()) return;
        QFile script(":/branding/kokei.fish");
        if (!script.open(QIODevice::ReadOnly)) return;
        const auto text=script.readAll();
        QSaveFile out(scratch.filePath("kokei.fish"));
        if (out.open(QIODevice::WriteOnly) && out.write(text)==text.size() && out.commit()) {
            startupFile=out.fileName();
            qputenv("KIZAMI_STARTUP",QFile::encodeName(startupFile));
            prepareFetch();
        }
    }

    void paletteForRoll(const QString &highlight) {
        if (!scratch.isValid()) return;
        auto rgb = [](const QColor &c) {
            return QString("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
        };
        QColor base(qEnvironmentVariable("KOKEI_BASE", "#101012"));
        QColor ink(qEnvironmentVariable("KOKEI_INK", "#fff8eb"));
        if (!base.isValid() || !ink.isValid()) return;
        const auto id = (highlight + base.name() + ink.name()).remove('#');
        const auto path = scratch.filePath("Kizami-" + id + ".colorscheme");
        if (!QFileInfo::exists(path)) {
            QString data = "[General]\nDescription=Kizami-" + id + "\nOpacity=1\n";
            auto add = [&](const QString &key, const QColor &value) {
                data += "[" + key + "]\nColor=" + rgb(value) + "\n";
            };
            add("Background",base);
            add("BackgroundIntense",base);
            add("Foreground",ink);
            add("ForegroundIntense",ink);
            const QStringList normal{"#19191a","#aa0000","#00aa00","#aa5500",
                                     "#5555ff","#aa00aa","#00aaaa",ink.name()};
            const QStringList bright{"#a59f97","#ff5555","#55ff55","#ffff55",
                                     (qEnvironmentVariableIsEmpty("KOKEI_ROOT") ? QStringLiteral("#78caff") : highlight),"#ff55ff","#55ffff","#ffffff"};
            for (int i=0; i<8; ++i) {
                const auto key = "Color" + QString::number(i);
                add(key,QColor(normal[i]));
                add(key+"Intense",QColor(bright[i]));
            }
            QSaveFile file(path);
            const auto bytes = data.toUtf8();
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() ||
                !file.commit()) return;
        }
        if (scheme == path) return;
        background = base.name();
        scheme = path;
        for (int i=0; i<pages->count(); ++i) {
            auto *s = page(i);
            for (auto *p : s->leaves) {
                p->surround = base;
                p->surround.setAlphaF(opacity->value()/100.0);
                p->term->setColorScheme(scheme);
                p->applyOpacity(opacity->value());
                p->term->update();
            }
            refresh(s);
        }
    }

    // rolls.py's pkill is specific to Kitty's argv. Address only the Fish
    // child of each of our own terminals. Never signal a default handler.
    void repaintFish(QTermWidget *term) {
        if (startupFile.isEmpty()) return;
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
        const int pid = term->getShellPID();
        if (pid <= 1) return;
        const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
        if (fd < 0) return;
        const QString base = QString("/proc/%1/").arg(pid);
        QFile args(base + "cmdline"), status(base + "status");
        if (QFileInfo(base + "exe").symLinkTarget() == QFileInfo(shellPath).canonicalFilePath() &&
            args.open(QIODevice::ReadOnly) && status.open(QIODevice::ReadOnly) &&
            args.readAll().contains("KIZAMI_LIVE_V1")) {
            for (const auto &line : status.readAll().split('\n')) {
                if (!line.startsWith("SigCgt:")) continue;
                const auto mask = line.mid(7).trimmed().toULongLong(nullptr,16);
                if (mask & (1ULL << (SIGUSR1 - 1)))
                    ::syscall(SYS_pidfd_send_signal, fd, SIGUSR1, nullptr, 0);
                break;
            }
        }
        ::close(fd);
#else
        Q_UNUSED(term);
#endif
    }

    void paintAccent(const QColor &color) {
        accent = color.name();
        const auto sheet = chrome.arg(uiColor());
        if (bar->styleSheet()!=sheet) {
            bar->setStyleSheet(sheet);
            bottom->setStyleSheet(sheet);
        }
        if (studioRoll) studioRoll->setStyleSheet("color: " + uiColor() + ";");
        tabs->setAccent(QColor(uiColor()));
        if (auto *s = selected()) refresh(s);
    }

    // A stylesheet on a splitter also repolishes every terminal below it.
    void styleHandles(QSplitter *split) {
        const auto css = QString("QSplitterHandle { background:#2a2a2d; }"
                                 "QSplitterHandle:hover { background:%1; }").arg(uiColor());
        for (int i=1; i<split->count(); ++i) {
            auto *handle=split->handle(i);
            if (handle && handle->styleSheet()!=css) handle->setStyleSheet(css);
        }
    }

    void finishTheme() {
        if (studio && studio->property("tint").toString()!=uiColor()) {
            studio->setProperty("tint",uiColor());
            styleStudio();
        }
        for (int i=0; i<pages->count(); ++i) {
            auto *s = page(i);
            for (auto *split : s->findChildren<QSplitter *>()) styleHandles(split);
            for (auto *p : s->leaves) {
                styleSearch(p);
                p->applyOpacity(opacity->value());
            }
            refresh(s);
        }
    }

    void acceptRoll(QStringList fields) {
        if (fields.size()!=5 || fields == previous) return;
        bool ok = false;
        int frame = fields[0].toInt(&ok);
        if (!ok || frame < 1 || fields[1].trimmed().isEmpty() ||
            fields[1].size()>32) return;
        static const QRegularExpression rgb("^#[a-fA-F0-9]{6}$");
        const QString hex = "#" + fields[2];
        if (!rgb.match(hex).hasMatch() || !rgb.match(fields[3]).hasMatch() ||
            !rgb.match(fields[4]).hasMatch()) return;
        const bool firstRoll = previous.isEmpty();
        const bool changed = !firstRoll ||
            fields[1]!=qEnvironmentVariable("KOKEI_STOCK") || hex.toLower()!=accent ||
            fields[3]!=qEnvironmentVariable("KOKEI_INK") ||
            fields[4]!=qEnvironmentVariable("KOKEI_BASE");
        previous = fields;
        const char *names[] = {"KOKEI_FRAME","KOKEI_STOCK","KOKEI_ACCENT",
                               "KOKEI_INK","KOKEI_BASE"};
        for (int j=0; j<5; ++j) qputenv(names[j], fields[j].toUtf8());
        paletteForRoll(hex);
        stockAccent = hex;
        if (tint) tint->setItemIcon(0,swatch(QColor(hex)));
        stock->setText("● " + fields[1].toUpper());
        if (studioRoll) studioRoll->setText(stock->text());
        if (changed)
            for (int i=0; i<pages->count(); ++i)
                for (auto *p : page(i)->leaves) repaintFish(p->term);
        fade.stop();
        QColor next(hex);
        if (firstRoll || next == QColor(accent) || qEnvironmentVariableIntValue("KIZAMI_REDUCED_MOTION")) {
            paintAccent(next);
            finishTheme();
        } else {
            fade.setStartValue(QColor(accent));
            fade.setEndValue(next);
            fade.start();
        }
    }

    // Initialise the palette before a terminal or visible window exists.
    // The normal watcher retries after startup if the first read fails.
    void initialRoll() {
        const QString root=qEnvironmentVariable("KOKEI_ROOT");
        if (root.isEmpty()) return;
        QProcess first;
        first.start(QStandardPaths::findExecutable("python3"),
                    QStringList{QDir(root).filePath("rolls.py"), "env"});
        if (!first.waitForFinished(1200)) {
            first.kill();
            first.waitForFinished(150);
            return;
        }
        if (first.exitStatus()!=QProcess::NormalExit || first.exitCode()!=0) return;
        auto data=QString::fromUtf8(first.readAllStandardOutput());
        if (data.endsWith('\n')) data.chop(1);
        acceptRoll(data.split('\n'));
    }

    void readRoll() {
        if (closing) return;
        if (reader.state()!=QProcess::NotRunning) { again=true; return; }
        again=false;
        reader.start(QStandardPaths::findExecutable("python3"), QStringList{rollScript, "env"});
    }

    void liveTheme() {
        finishTheme();
        const auto root = qEnvironmentVariable("KOKEI_ROOT");
        if (root.isEmpty()) return;
        rollScript = QDir(root).filePath("rolls.py");
        if (!QFileInfo(rollScript).isReadable()) return;
        fade.setDuration(speed->value() + 100);
        fade.setEasingCurve(QEasingCurve::OutCubic);
        connect(&fade, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &v){ paintAccent(v.value<QColor>()); });
        connect(&fade, &QVariantAnimation::finished, this, &Kizami::finishTheme);
        debounce.setSingleShot(true);
        debounce.setInterval(85);
        connect(&debounce, &QTimer::timeout, this, &Kizami::readRoll);
        connect(&reader, &QProcess::finished, this, [this](int code, QProcess::ExitStatus how) {
            auto data = QString::fromUtf8(reader.readAllStandardOutput());
            auto errors = reader.readAllStandardError();
            if (closing) return;
            if (again) { debounce.start(); return; }
            if (code || how!=QProcess::NormalExit) {
                qWarning() << "Keeping last Kokei theme" << errors.left(200);
                return;
            }
            if (data.endsWith('\n')) data.chop(1);
            acceptRoll(data.split('\n'));
        });
        connect(&reader, &QProcess::errorOccurred, this, [](QProcess::ProcessError err){
            qWarning() << "Kokei reader error" << err;
        });
        auto *timeout = new QTimer(this);
        timeout->setSingleShot(true);
        connect(&reader, &QProcess::started, timeout, [timeout]{ timeout->start(4000); });
        connect(&reader, &QProcess::finished, timeout, [timeout]{ timeout->stop(); });
        connect(timeout, &QTimer::timeout, &reader, &QProcess::kill);

        // Watch the directories: rolls.py writes a temporary file then replaces
        // the old inode. Periodic metadata checks also cover missing directories.
        const QStringList paths{QDir::homePath()+"/.config/kairo-kokei/rolls.json",
                                QDir::homePath()+"/.local/state/kairo-kokei/frame"};
        auto check = [this,paths](bool force) {
            QString signature;
            for (const auto &path : paths) {
                QFileInfo info(path);
                const auto dir = info.absolutePath();
                if (!files.directories().contains(dir) && QDir(dir).exists())
                    files.addPath(dir);
                signature += QString("/%1:%2").arg(info.size())
                             .arg(info.lastModified().toMSecsSinceEpoch());
            }
            if (force || signature != files.property("snapshot").toString()) {
                files.setProperty("snapshot", signature);
                debounce.start();
            }
        };
        connect(&files, &QFileSystemWatcher::directoryChanged, this,
                [check](const QString &){ check(true); });
        auto *fallback = new QTimer(this);
        connect(fallback, &QTimer::timeout, this, [check]{ check(false); });
        fallback->start(2000);
        check(true);
    }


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
                : p == s->active ? uiColor() : "#262629";
            p->surround=QColor(background);
            p->surround.setAlphaF(opacity->value()/100.0);
            p->outline=s->leaves.size()>1 ? QColor(edge) : QColor();
            p->update();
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
        for (auto *p : page(i)->leaves) p->applyOpacity(opacity->value());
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

    // Use a single non-blocking, window-modal card. Keep the original
    // target even if a shell exits or a tab is renumbered while it is open.
    template<class Action>
    void confirmClose(const QString &question, const QString &actionText,
                      const QString &message, QWidget *target, Action proceed) {
        if (closing) return;
        if (pendingClose) { pendingClose->raise(); pendingClose->activateWindow(); return; }
        if (!askBeforeClose->isChecked()) { proceed(); return; }

        auto *dialog=new QDialog(this, Qt::Dialog | Qt::FramelessWindowHint);
        pendingClose=dialog;
        dialog->setObjectName("closeCard");
        dialog->setWindowTitle(question);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setFixedWidth(396);
        auto *box=new QVBoxLayout(dialog);
        box->setContentsMargins(21,19,21,18);
        box->setSpacing(11);
        auto *tag=new QLabel("K I Z A M I    /    SESSION",dialog);
        tag->setObjectName("tag");
        auto *heading=new QLabel(question,dialog);
        heading->setObjectName("heading");
        heading->setWordWrap(true);
        auto *detail=new QLabel(message,dialog);
        detail->setWordWrap(true);
        auto *skip=new StudioSwitch("Don't ask again");
        skip->setToolTip("Applies to windows, tabs and panes. Change it in Appearance Studio.");
        box->addWidget(tag);
        box->addWidget(heading);
        box->addWidget(detail);
        box->addWidget(skip);
        auto *buttons=new QHBoxLayout;
        auto *cancel=new QPushButton("Cancel",dialog);
        auto *accept=new QPushButton(actionText,dialog);
        accept->setObjectName("accept");
        accept->setAutoDefault(false);
        cancel->setDefault(true);
        buttons->addStretch();
        buttons->addWidget(cancel);
        buttons->addWidget(accept);
        box->addLayout(buttons);

        QColor ink(uiColor());
        if (ink.lightnessF()<0.39) ink=QColor("#dedede");
        skip->setProperty("accent",ink.name());
        dialog->setStyleSheet(QString(R"card(
            QDialog#closeCard { background:#18181b; border:1px solid #424247; }
            QLabel, QCheckBox, QPushButton { font:13px "Sans Serif"; color:#c9c7c2; }
            QLabel#tag { font:12px "DotMatrix Mono"; color:%1; }
            QLabel#heading { font:bold 18px "Sans Serif"; color:#fff8eb; }
            QPushButton { padding:7px 14px; background:#29292e; border-radius:4px;
                          border:1px solid #494950; color:#fff8eb; }
            QPushButton:hover, QPushButton:focus { border-color:%1; }
            QPushButton#accept { background:%1; color:#101012; font-weight:bold; }
            QPushButton#accept:focus, QPushButton#accept:hover { border-color:white; }
        )card").arg(ink.name()));
        connect(cancel,&QPushButton::clicked,dialog,&QDialog::reject);
        connect(accept,&QPushButton::clicked,dialog,&QDialog::accept);
        if (target!=this) connect(target,&QObject::destroyed,dialog,&QDialog::reject);
        connect(dialog,&QDialog::finished,this,[this,dialog,skip,proceed](int result){
            if (pendingClose!=dialog) return;
            pendingClose=nullptr;
            if (closing) return;
            if (result==QDialog::Accepted) {
                if (skip->isChecked()) {
                    QSignalBlocker guard(askBeforeClose);
                    askBeforeClose->setChecked(false);
                    flush.stop();
                    storeStudio();
                }
                proceed();
            }
            if (!closing && !studioOpen && current()) current()->setFocus();
        });
        dialog->open();
        cancel->setFocus();
    }

    void requestClose(int i) {
        if (i<0 || i>=pages->count()) return;
        QPointer<Session> s=page(i);
        const auto count=s->leaves.size();
        confirmClose(QString("Close tab %1?").arg(number(i)), "Close tab",
            count==1 ? QString("Running commands in this tab may stop.")
                     : QString("All %1 panes in this tab will close. Running commands may stop.").arg(count),
            s.data(),[this,s]{ if (s) removeSession(s.data()); });
    }

    void closeFocused() {
        QPointer<Session> s=selected();
        if (!s || !s->active) return;
        QPointer<Pane> p=s->active;
        const bool last=s->leaves.size()==1;
        const bool only=last && pages->count()==1;
        confirmClose(only ? "Close Kizami?" : last ? "Close this tab?" : "Close this pane?",
                     only ? "Close window" : last ? "Close tab" : "Close pane",
                     "Running commands in this pane may stop.",p.data(),
                     [this,s,p]{ if (s && p) removePane(s.data(),p.data()); });
    }

    void closeEvent(QCloseEvent *event) override {
        if (!approvedWindowClose && pages->count() && askBeforeClose->isChecked()) {
            event->ignore();
            int count=0;
            for (int i=0;i<pages->count();++i) count+=page(i)->leaves.size();
            confirmClose("Close Kizami?", "Close window",
                count==1 ? QString("Running commands in this window may stop.")
                         : QString("All %1 terminal sessions will close. Running commands may stop.").arg(count),
                this,[this]{ approvedWindowClose=true; close(); });
            return;
        }
        closing=true;
        if (pendingClose) pendingClose->reject();
        if (flush.isActive()) { flush.stop(); storeStudio(); }
        event->accept();
    }

    Pane *makePane(Session *s) {
        QString path = firstPane && !initialDirectory.isEmpty() ? initialDirectory : directory(current());
        const bool commandPane=firstPane && !initialCommand.isEmpty();
        firstPane=false;
        if (path.isEmpty() || !QDir(path).exists()) path = QDir::homePath();
        auto *p = new Pane;
        auto *term = p->term;
        term->setProperty("folder", path);
        term->setWorkingDirectory(path);
        term->setShellProgram(commandPane ? initialCommand.first() : shellPath);
        if (commandPane) term->setArgs(initialCommand.mid(1));
        else if (!startupFile.isEmpty())
            term->setArgs(QStringList{"--no-config", "-C", "source \"$KIZAMI_STARTUP\" # KIZAMI_LIVE_V1"});
        p->surround=QColor(background);
        term->setColorScheme(scheme);
        term->setMargin(0);
        term->setTerminalSizeHint(false);
        term->setHistorySize(history->value());
        appearance(p);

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
        const bool across = direction == Qt::Horizontal;
        const int available = across ? old->width() : old->height();
        const int needed = 2 * (across ? old->minimumWidth() : old->minimumHeight()) + 5;
        if (available < needed) {
            QToolTip::showText(old->mapToGlobal(old->rect().center()),
                across ? "Too narrow to split. Widen this pane or open a tab."
                       : "Too short to split. Enlarge this pane or open a tab.", old);
            return;
        }
        auto *parent = static_cast<QSplitter *>(old->parentWidget());
        auto *pair = new QSplitter(direction);
        pair->setFrameShape(QFrame::NoFrame);
        pair->setChildrenCollapsible(false);
        pair->setHandleWidth(5);

        auto *fresh = makePane(s);
        parent->replaceWidget(parent->indexOf(old), pair);
        pair->addWidget(old);
        pair->addWidget(fresh);
        styleHandles(pair);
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
        QTimer::singleShot(0, fresh, [this,fresh]{ fresh->applyOpacity(opacity->value()); });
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
        QTimer::singleShot(0, p, [this,p]{ p->applyOpacity(opacity->value()); });
        activate(i);
    }

    // Panel geometry is independent of the terminal layout and PTY size.
    void positionStudio() {
        if (!studio) return;
        const auto area = pages->geometry();
        const int w = qMin(370, area.width());
        studio->setGeometry(area.x()+area.width()-qRound(w*progress),area.y(),w,area.height());
        studio->raise();
    }
    // Extend the existing Qt prompt so the terminal keeps its original
    // clipboard snapshot, preview, input handling and bracketed paste rules.
    void setupPastePrompt(QMessageBox *box) {
        if (!box || box->checkBox() || !box->button(QMessageBox::Yes)
            || !box->button(QMessageBox::No)) return;
        const auto title=box->windowTitle();
        if (title!="Paste multiline text" &&
            title!=QCoreApplication::translate("Konsole::TerminalDisplay","Paste multiline text") &&
            title!=QCoreApplication::translate("TerminalDisplay","Paste multiline text")) return;
        auto *skip=new QCheckBox("Don’t show again",box);
        skip->setToolTip("Restore in Appearance Studio → Window → Confirm multiline paste.");
        box->setCheckBox(skip);
        connect(box,&QDialog::finished,this,[this,skip](int result) {
            if (result!=QMessageBox::Yes || !skip->isChecked()) return;
            QSignalBlocker guard(askBeforePaste);
            askBeforePaste->setChecked(false);
            for (int i=0;i<pages->count();++i)
                for (auto *pane : page(i)->leaves)
                    pane->term->setConfirmMultilinePaste(false);
            flush.stop();
            storeStudio();
        });
    }

    void zoomPane(Pane *p, int step) {
        if (!p) return;
        const int base=points->value();
        const int old=qBound(7,base+p->term->property("zoomOffset").toInt(),32);
        p->term->setProperty("zoomOffset",step ? qBound(7,old+step,32)-base : 0);
        appearance(p);
    }
    void zoomFocused(int step) {
        auto *s=selected();
        if (s) zoomPane(s->active,step);
    }
    QString menuTheme() const {
        return QString(R"css(
            QMenu { background:#18181b; color:#eeeae3; border:1px solid #393940;
                    padding:5px; font:13px "DotMatrix Mono"; }
            QMenu::item { padding:7px 24px 7px 12px; }
            QMenu::item:selected { background:#303036; color:%1; }
            QMenu::item:disabled { color:#77777d; }
            QMenu::separator { height:1px; background:#393940; margin:4px 6px; }
        )css").arg(uiColor());
    }
    void styleSearch(Pane *p) {
        // Scope the stylesheet to the search container, not the terminal display.
        for (auto *field : p->term->findChildren<QLineEdit *>()) {
            auto *panel=field->parentWidget();
            if (!panel || panel==p->term) continue;
            // The generated form can be nested inside the actual SearchBar.
            // Style that outer widget, never the QTermWidget or its display.
            for (auto *ancestor=panel->parentWidget(); ancestor && ancestor!=p->term;
                 ancestor=ancestor->parentWidget()) {
                if (QString::fromLatin1(ancestor->metaObject()->className()).contains("SearchBar",Qt::CaseInsensitive)) {
                    panel=ancestor;
                    break;
                }
            }
            panel->setObjectName("kizamiSearchPanel");
            panel->setAttribute(Qt::WA_StyledBackground, true);
            if (auto *frame=qobject_cast<QFrame *>(panel)) frame->setFrameShape(QFrame::NoFrame);
            // Remove native frame/palette painting from the search-only subtree.
            for (auto *child : panel->findChildren<QWidget *>()) {
                if (child==field || qobject_cast<QAbstractButton *>(child)) continue;
                child->setAutoFillBackground(false);
                if (auto *frame=qobject_cast<QFrame *>(child)) frame->setFrameShape(QFrame::NoFrame);
                if (auto *layout=child->layout()) {
                    layout->setContentsMargins(0,0,0,0);
                    layout->setSpacing(4);
                }
            }
            if (auto *layout=p->term->layout()) layout->setSpacing(0);
            panel->setAutoFillBackground(false);
            if (auto *layout=panel->layout()) {
                layout->setContentsMargins(6,4,6,4);
                layout->setSpacing(4);
            }
            const auto sheet=QString(R"css(
                QWidget#kizamiSearchPanel { background-color:#18181b; border:1px solid %1; }
                QWidget#kizamiSearchPanel QWidget { background:transparent; color:#eeeae3; font:13px "DotMatrix Mono"; }
                QWidget#kizamiSearchPanel QLabel { background:transparent; border:none; padding:0 3px; }
                QWidget#kizamiSearchPanel QFrame { background:transparent; border:none; }
                QWidget#kizamiSearchPanel QLineEdit { background:#242427; color:#eeeae3; border:1px solid #424249;
                    padding:4px 7px; selection-background-color:%1; selection-color:%2; }
                QWidget#kizamiSearchPanel QLineEdit:focus { border-color:%1; }
                QWidget#kizamiSearchPanel QLineEdit[noMatch="true"] { color:#ff786b; border-color:#ff786b; }
                QToolButton, QPushButton { background:#18181b; color:#eeeae3;
                    border:1px solid transparent; padding:4px 7px; }
                QToolButton:hover, QPushButton:hover { border-color:%1; color:%1; }
                QToolButton:checked, QPushButton:checked { background:#414148; }
            )css").arg(uiColor(),QColor(uiColor()).lightnessF()<0.42 ? "#ffffff" : "#101012") + menuTheme();
            if (panel->styleSheet()!=sheet) panel->setStyleSheet(sheet);
            // QTermWidget uses a red Base palette for unsuccessful searches.
            // Detect that state and keep the background dark via the stylesheet.
            if (!field->property("kizamiSearchStyled").toBool()) {
                field->setProperty("kizamiSearchStyled",true);
                auto *timer=new QTimer(field);
                connect(timer,&QTimer::timeout,field,[field]{
                    if (!field->isVisible()) return;
                    const QColor base=field->palette().color(QPalette::Base);
                    const bool miss=base.red()>base.green()+35 && base.red()>base.blue()+35;
                    if (field->property("noMatch").toBool()!=miss) {
                        field->setProperty("noMatch",miss);
                        field->style()->unpolish(field); field->style()->polish(field); field->update();
                    }
                });
                timer->start(150);
            }
        }
    }
    void terminalMenu(Pane *p, const QPoint &pos) {
        QMenu menu(this);
        menu.setStyleSheet(menuTheme());
        auto *copy=menu.addAction("Copy");
        auto *paste=menu.addAction("Paste");
        auto *search=menu.addAction("Find in scrollback");
        menu.addSeparator();
        auto *plus=menu.addAction("Zoom in");
        auto *minus=menu.addAction("Zoom out");
        auto *reset=menu.addAction("Reset zoom");
        QPointer<Pane> guard(p);
        auto *chosen=menu.exec(pos);
        if (!guard || !chosen) return;
        if (chosen==copy) p->term->copyClipboard();
        else if (chosen==paste) p->term->pasteClipboard();
        else if (chosen==search) { p->term->toggleShowSearchBar(); styleSearch(p); }
        else if (chosen==plus) zoomPane(p,1);
        else if (chosen==minus) zoomPane(p,-1);
        else if (chosen==reset) zoomPane(p,0);
    }

    bool eventFilter(QObject *object, QEvent *e) override {
        if (e->type()==QEvent::ContextMenu && isActiveWindow()) {
            auto *w=qobject_cast<QWidget *>(object);
            auto *s=selected();
            if (w && s) for (auto *p : s->leaves) {
                if (w==p->term || p->term->isAncestorOf(w)) {
                    // Leave text editing menus in the native search field alone.
                    if (qobject_cast<QLineEdit *>(w)) break;
                    auto *ce=static_cast<QContextMenuEvent *>(e);
                    terminalMenu(p,ce->globalPos());
                    return true;
                }
            }
        }
        if (e->type()==QEvent::Show && askBeforePaste && askBeforePaste->isChecked())
            setupPastePrompt(qobject_cast<QMessageBox *>(object));
        if (object == pages && (e->type()==QEvent::Resize || e->type()==QEvent::Move))
            positionStudio();
        return QMainWindow::eventFilter(object,e);
    }
    void toggleStudio() {
        drawer.stop();
        studioOpen = !studioOpen;
        escapeStudio->setEnabled(studioOpen);
        if (!studioOpen && flush.isActive()) { flush.stop(); storeStudio(); }
        if (studioOpen) {
            studio->show();
            positionStudio();
            studio->setFocus();
        } else if (current()) current()->setFocus();
        const qreal dest = studioOpen ? 1.0 : 0.0;
        if (reduced->isChecked() || qFuzzyCompare(progress+1,dest+1)) {
            progress=dest;
            positionStudio();
            studio->setVisible(studioOpen);
            return;
        }
        drawer.setDuration(qMax(1,qRound((speed->value()+60)*qAbs(dest-progress))));
        drawer.setStartValue(progress);
        drawer.setEndValue(dest);
        drawer.start();
    }

    void appearance(Pane *p) {
        auto *t = p->term;
        QFont f(family->currentFont().family(),qBound(7, points->value()+t->property("zoomOffset").toInt(), 32));
        // Keep normal text in the selected face. Only the banner uses the
        // two private glyphs in the bundled, process-local fallback.
        if (!startupFile.isEmpty() && qEnvironmentVariableIsSet("KIZAMI_SOLID_CAPS"))
            f.setFamilies(QStringList{family->currentFont().family(), QStringLiteral("Kizami Caps")});
        f.setStyleHint(QFont::Monospace);
        f.setFixedPitch(true);
        f.setBold(bold->isChecked());
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        const quint32 enabled = ligatures->isChecked() ? 1u : 0u;
        f.setFeature("liga",enabled);
        f.setFeature("clig",enabled);
        f.setFeature("calt",enabled);
#endif
        // QFont::toString() does not reliably include feature tags.
        if (t->property("studioFont").value<QFont>() != f) {
            t->setTerminalFont(f);
            t->setProperty("studioFont",QVariant::fromValue(f));
        }
        const int m = qMax(1,inset->value());
        p->layout()->setContentsMargins(m,m,m,m);
        p->applyOpacity(opacity->value());
        using Shape = Konsole::Emulation::KeyboardCursorShape;
        t->setKeyboardCursorShape(cursor->currentIndex()==1 ? Shape::BlockCursor :
                                  cursor->currentIndex()==2 ? Shape::UnderlineCursor : Shape::IBeamCursor);
        t->setBlinkingCursor(blink->isChecked());
        t->setConfirmMultilinePaste(askBeforePaste->isChecked());
        t->update();
    }

    void applyStudio() {
        if (loading) return;
        const bool less = reduced->isChecked();
        qputenv("KIZAMI_REDUCED_MOTION", less ? "1" : "0");
        tabs->setSpeed(speed->value());
        fade.setDuration(speed->value()+100);
        bar->setVisible(!minimal->isChecked());
        bottom->setVisible(!minimal->isChecked() && showStatus->isChecked());
        showStatus->setEnabled(!minimal->isChecked());
        customRow->setVisible(tint->currentIndex()==7);
        speed->setEnabled(!less);
        if (less && drawer.state()==QAbstractAnimation::Running)
            drawer.setCurrentTime(drawer.duration());
        fade.stop();
        paintAccent(QColor(stockAccent));
        for (int i=0; i<pages->count(); ++i)
            for (auto *p : page(i)->leaves) appearance(p);
        finishTheme();
        positionStudio();
    }

    void storeStudio() {
        prefs.setValue("font",family->currentFont().family());
        prefs.setValue("points",points->value());
        prefs.setValue("bold",bold->isChecked());
        prefs.setValue("ligatures",ligatures->isChecked());
        prefs.setValue("padding",inset->value());
        prefs.setValue("opacity",opacity->value());
        prefs.setValue("cursor",cursor->currentIndex());
        prefs.setValue("blink",blink->isChecked());
        prefs.setValue("status",showStatus->isChecked());
        prefs.setValue("accent",tint->currentIndex());
        prefs.setValue("customHex",customHex);
        prefs.setValue("minimal",minimal->isChecked());
        prefs.setValue("confirmMultilinePaste",askBeforePaste->isChecked());
        prefs.setValue("confirmClose",askBeforeClose->isChecked());
        prefs.setValue("duration",speed->value());
        prefs.setValue("reduced",reduced->isChecked());
        prefs.setValue("history",history->value());
        prefs.sync();
        saved->setText(prefs.status()==QSettings::NoError ? "Saved" : "Save failed");
    }

    void loadStudio(bool reset) {
        loading=true;
        auto value=[this,reset](QString k, QVariant fallback) {
            return reset ? fallback : prefs.value(k,fallback);
        };
        family->setCurrentFont(QFont(monoFamily(value("font",QStringLiteral("DotMatrix Mono")).toString())));
        points->setValue(value("points",12).toInt());
        bold->setChecked(value("bold",false).toBool());
        ligatures->setChecked(value("ligatures",false).toBool());
        inset->setValue(value("padding",18).toInt());
        opacity->setValue(value("opacity",100).toInt());
        cursor->setCurrentIndex(qBound(0,value("cursor",0).toInt(),2));
        blink->setChecked(value("blink",true).toBool());
        showStatus->setChecked(value("status",true).toBool());
        minimal->setChecked(value("minimal",false).toBool());
        askBeforePaste->setChecked(value("confirmMultilinePaste",true).toBool());
        askBeforeClose->setChecked(value("confirmClose",true).toBool());
        const auto stored=value("customHex",QStringLiteral("#ff4937")).toString();
        setHex(stored);
        tint->setCurrentIndex(qBound(0,value("accent",0).toInt(),tint->count()-1));
        speed->setValue(value("duration",160).toInt());
        reduced->setChecked(envReduced || value("reduced",false).toBool());
        history->setValue(value("history",5000).toInt());
        loading=false;
        applyStudio();
        if (reset) {
            storeStudio();
        } else {
            const bool loaded = prefs.contains("font") && prefs.contains("opacity");
            saved->setText(prefs.status()!=QSettings::NoError ? "Read error" :
                           loaded ? "Loaded" : "Defaults");
            saved->setToolTip(QString("At launch: %1, %2 pt, %3% opacity\n%4")
                .arg(family->currentFont().family()).arg(points->value())
                .arg(opacity->value()).arg(prefs.fileName()));
        }
    }

    void setHex(QString code) {
        code=code.trimmed();
        if (!code.startsWith('#')) code.prepend('#');
        if (!QRegularExpression("^#[0-9A-Fa-f]{6}$").match(code).hasMatch()) {
            hexField->setText(customHex.toUpper());
            return;
        }
        customHex=code.toLower();
        hexField->setText(customHex.toUpper());
        const QSignalBlocker guard(tint);
        tint->setItemData(7,customHex);
        tint->setItemIcon(7,swatch(QColor(customHex)));
        pick->setIcon(swatch(QColor(customHex)));
    }

    void styleStudio() {
        for (auto *item : studio->findChildren<QCheckBox *>()) {
            item->setProperty("accent",uiColor()); item->update();
        }
        for (auto *item : {cursor,tint,static_cast<QComboBox *>(family)}) {
            item->setProperty("accent",uiColor()); item->update();
        }
        studio->setStyleSheet(QString(R"css(
          QFrame#studio {background:#18181b; border:0; border-left:1px solid #39393e;}
          QWidget {color:#eeeae3; font: 13px "Sans Serif";}
          QScrollArea, QWidget#controls, QLabel, QCheckBox {background:transparent; border:none;}
          QLabel#heading {font: 18px "DotMatrix Mono"; letter-spacing:1px;}
          QLineEdit#hex {background:#242427; border:1px solid #424249; padding:6px;
                         font:14px "Monospace";border-radius:4px;}
          QLineEdit#hex:focus {border-color:%1;}
          QComboBox QAbstractItemView::item {padding:6px; min-height:19px;}
          QComboBox QAbstractItemView::item:selected {background:#414149; color:white;}
          QSpinBox {padding:5px 2px;}
          QLabel#section {color:%1; font: 12px "DotMatrix Mono"; padding-top:10px;}
          QLabel#quiet {color:#b4b1ac; font-size:12px;}
          QPushButton,QSpinBox,QComboBox {background:#26262b; border:1px solid #393940;
              border-radius:4px; padding:6px 8px; min-height:17px;}
          QComboBox#fontChoice {background:transparent; border:none; padding:0 2px 0 8px;}
          QComboBox#fontChoice::drop-down {subcontrol-origin:border; subcontrol-position:top right;
              width:32px; border:none; background:transparent;}
          QComboBox#fontChoice::down-arrow {image:none; border:none;}
          QComboBox#fontChoice QLineEdit {background:transparent; border:none; margin:0; padding:0;
              color:#eeeae3; selection-background-color:#48484e; selection-color:white;}
          QComboBox QAbstractItemView {background:#242427; color:#eeeae3; selection-background-color:#47474c;}
          QPushButton:hover,QPushButton:focus,QComboBox:focus,QSpinBox:focus {border-color:%1;}
          QPushButton#done {background:%1; color:%2; font-weight:bold;}
          QSlider::groove:horizontal {background:#414148; height:4px; border-radius:2px;}
          QSlider::sub-page:horizontal {background:%1; border-radius:2px;}
          QSlider::handle:horizontal {background:%1; width:12px; margin:-4px 0; border-radius:6px;}
          QScrollBar:vertical {width:7px; background:#18181b;}
          QScrollBar::handle:vertical {background:#505055; min-height:28px; border-radius:3px;}
          QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
        )css").arg(uiColor(),QColor(uiColor()).lightnessF()<0.42 ? "#ffffff" : "#101012"));
    }

    void createStudio(QWidget *root) {
        studio=new QFrame(root);
        studio->setObjectName("studio");
        studio->setFocusPolicy(Qt::StrongFocus);
        studio->hide();
        pages->installEventFilter(this);
        auto *column=new QVBoxLayout(studio);
        column->setContentsMargins(18,16,14,14);
        column->setSpacing(12);
        auto *head=new QHBoxLayout;
        auto *title=new QLabel("APPEARANCE STUDIO");
        title->setObjectName("heading");
        head->addWidget(title,1);
        auto *closeButton=new QPushButton("×");
        closeButton->setAccessibleName("Close Appearance Studio");
        closeButton->setFixedWidth(32);
        head->addWidget(closeButton);
        column->addLayout(head);
        studioRoll=new QLabel(stock->text());
        studioRoll->setTextFormat(Qt::PlainText);
        column->addWidget(studioRoll);
        auto *scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *controls=new QWidget;
        controls->setObjectName("controls");
        controls->setAutoFillBackground(false);
        auto *list=new QVBoxLayout(controls);
        list->setContentsMargins(0,0,10,8);
        list->setSpacing(9);
        scroll->setWidget(controls);
        controls->setAutoFillBackground(false);
        column->addWidget(scroll,1);
        auto changed=[this]{
            if (loading || !saved) return;
            applyStudio();
            saved->setText("Saving…");
            flush.start();
        };
        auto section=[list](QString name) {
            auto *l=new QLabel(name);
            l->setObjectName("section");
            list->addWidget(l);
        };
        auto field=[list](QString name,QWidget *w) {
            auto *line=new QHBoxLayout;
            line->addWidget(new QLabel(name),1);
            w->setAccessibleName(name);
            line->addWidget(w);
            list->addLayout(line);
        };
        auto spin=[&](QString name,int lo,int hi,QString unit) {
            auto *v=new QSpinBox;
            v->setRange(lo,hi);
            v->setSuffix(unit);
            v->setKeyboardTracking(false);
            v->setButtonSymbols(QAbstractSpinBox::NoButtons);
            v->setAlignment(Qt::AlignCenter);
            v->setAccessibleName(name);
            v->setFixedWidth(hi>100 ? 104 : 68);
            auto *wrap=new QWidget;
            auto *group=new QHBoxLayout(wrap);
            group->setContentsMargins(0,0,0,0);
            group->setSpacing(3);
            auto *minus=new QPushButton("−");
            auto *plus=new QPushButton("+");
            minus->setAccessibleName("Decrease "+name);
            plus->setAccessibleName("Increase "+name);
            for (auto *b : {minus,plus}) {
                b->setAutoRepeat(true);
                b->setFixedWidth(30);
            }
            connect(minus,&QPushButton::clicked,v,[v]{v->stepDown();});
            connect(plus,&QPushButton::clicked,v,[v]{v->stepUp();});
            group->addWidget(minus); group->addWidget(v); group->addWidget(plus);
            field(name,wrap);
            connect(v,&QSpinBox::valueChanged,this,changed);
            return v;
        };
        auto check=[&](QString name) {
            auto *v=new StudioSwitch(name);
            list->addWidget(v);
            connect(v,&QCheckBox::toggled,this,changed);
            return v;
        };
        auto slider=[&](QString name,int lo,int hi,QString unit) {
            auto *v=new QSlider(Qt::Horizontal);
            auto *label=new QLabel;
            label->setObjectName("quiet");
            field(name,label);
            v->setAccessibleName(name);
            v->setRange(lo,hi);
            v->setMinimumHeight(18);
            list->addWidget(v);
            auto updateLabel=[label,unit](int n){ label->setText(QString::number(n)+unit); };
            updateLabel(v->value());
            connect(v,&QSlider::valueChanged,label,updateLabel);
            connect(v,&QSlider::valueChanged,this,changed);
            return v;
        };

        section("01 / TYPE");
        family=new StudioFontChoice;
        family->setAccessibleName("Terminal font");
        family->setFontFilters(QFontComboBox::MonospacedFonts);
        family->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        family->setMinimumContentsLength(12);
        list->addWidget(family);
        connect(family,&QFontComboBox::currentFontChanged,this,changed);
        points=spin("Font size",7,32," pt");
        bold=check("Bold text");
        ligatures=check("Font ligatures");
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        ligatures->setToolTip("Combine operators such as -> and != in supported fonts.");
#else
        ligatures->setEnabled(false);
        ligatures->setToolTip("Font ligatures require Qt 6.7 or later.");
#endif

        section("02 / SURFACE");
        inset=slider("Pane padding",1,40," px");
        opacity=slider("Background opacity",40,100,"%");
        tint=new StudioChoice;
        tint->addItem(qEnvironmentVariableIsEmpty("KOKEI_ROOT") ? "Default" : "Follow roll",QString());
        tint->addItem("Signal","#ff4937");
        tint->addItem("Phosphor","#76edaf");
        tint->addItem("Amber","#ffb345");
        tint->addItem("Carbon","#dedede");
        tint->addItem("Blueprint","#78caff");
        tint->addItem("Thermal","#ffeccc");
        tint->addItem("Custom",customHex);
        tint->setItemIcon(0,swatch(QColor(stockAccent)));
        for (int i=1;i<tint->count();++i)
            tint->setItemIcon(i,swatch(QColor(tint->itemData(i).toString())));
        field("Interface accent",tint);
        customRow=new QWidget;
        auto *colours=new QHBoxLayout(customRow);
        colours->setContentsMargins(0,0,0,0);
        hexField=new QLineEdit;
        hexField->setObjectName("hex");
        hexField->setAccessibleName("Custom interface colour, six hex digits");
        hexField->setMaxLength(7);
        hexField->setPlaceholderText("#RRGGBB");
        pick=new QPushButton("Pick colour");
        colours->addWidget(hexField,1); colours->addWidget(pick);
        list->addWidget(customRow);
        connect(hexField,&QLineEdit::editingFinished,this,[this,changed]{
            const auto before=customHex;
            setHex(hexField->text());
            if (before!=customHex) changed();
        });
        connect(pick,&QPushButton::clicked,this,[this,changed]{
            const QColor c=QColorDialog::getColor(QColor(customHex),this,
                "Kizami · Interface accent",QColorDialog::DontUseNativeDialog);
            if (c.isValid()) {setHex(c.name()); changed();}
        });
        connect(tint,&QComboBox::currentIndexChanged,this,changed);

        section("03 / CURSOR");
        cursor=new StudioChoice;
        cursor->addItems({"Beam","Block","Underline"});
        field("Shape",cursor);
        connect(cursor,&QComboBox::currentIndexChanged,this,changed);
        blink=check("Blink cursor");

        section("04 / WINDOW");
        minimal=check("Minimal mode   ·   Ctrl+Shift+M");
        minimal->setToolTip("Hide both bars. Ctrl+Shift+M restores them. Ctrl+, opens Studio.");
        showStatus=check("Show status bar");
        askBeforeClose=check("Confirm before closing");
        askBeforeClose->setToolTip("Ask before closing windows, tabs or panes. Turning this off can stop running commands without warning.");
        askBeforePaste=check("Confirm multiline paste");
        askBeforePaste->setToolTip("Pasting multiple lines can run commands immediately. Keep this on to review them first.");
        speed=slider("Tab animation",70,400," ms");
        reduced=check("Reduce motion");
        reduced->setObjectName("motion");
        reduced->setEnabled(!envReduced);
        history=spin("New shell scrollback",500,100000," lines");
        history->setSingleStep(500);
        list->addStretch();

        auto *foot=new QHBoxLayout;
        auto *reset=new QPushButton("Reset defaults");
        saved=new QLabel("Auto-save");
        saved->setObjectName("quiet");
        auto *done=new QPushButton("Done");
        done->setObjectName("done");
        foot->addWidget(reset);
        foot->addStretch();
        foot->addWidget(saved);
        foot->addWidget(done);
        column->addLayout(foot);
        flush.setSingleShot(true);
        flush.setInterval(250);
        connect(&flush,&QTimer::timeout,this,&Kizami::storeStudio);
        connect(reset,&QPushButton::clicked,this,[this]{flush.stop(); loadStudio(true);});
        connect(closeButton,&QPushButton::clicked,this,[this]{toggleStudio();});
        connect(done,&QPushButton::clicked,this,[this]{toggleStudio();});
        auto *esc=new QShortcut(QKeySequence(Qt::Key_Escape),studio);
        esc->setContext(Qt::WidgetWithChildrenShortcut);
        esc->setEnabled(false);
        connect(esc,&QShortcut::activated,this,[this]{if (studioOpen) toggleStudio();});
        escapeStudio=esc;
        drawer.setEasingCurve(QEasingCurve::OutCubic);
        connect(&drawer,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){
            progress=v.toReal(); positionStudio();
        });
        connect(&drawer,&QVariantAnimation::finished,this,[this]{
            if (!studioOpen) studio->hide();
        });
        loadStudio(false);
    }
    QShortcut *escapeStudio = nullptr;

public:
    explicit Kizami(const QString &shell, const QString &dir, const QStringList &command)
        : shellPath(shell), initialDirectory(dir), initialCommand(command) {
        setWindowTitle("Kizami");
        setWindowFlag(Qt::FramelessWindowHint);
        resize(1100, 700);
        const bool standalone=qEnvironmentVariableIsEmpty("KOKEI_ROOT");
        accent = standalone ? QStringLiteral("#ff4937") : qEnvironmentVariable("KOKEI_ACCENT", "dedede");
        if (!accent.startsWith('#')) accent.prepend('#');
        accent = QColor(accent).isValid() ? QColor(accent).name() : QString("#dedede");
        stockAccent = accent;
        setAttribute(Qt::WA_TranslucentBackground);
        paletteForRoll(accent);
        prepareStartup();
        pages->setFrameShape(QFrame::NoFrame);
        auto *root = new QWidget;
        setCentralWidget(root);
        auto *layout = new QVBoxLayout(root);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);

        bar->setFixedHeight(38);
        auto *row = new QHBoxLayout(bar);
        row->setContentsMargins(14,0,6,0);
        row->setSpacing(5);
        layout->addWidget(bar);
        layout->addWidget(pages, 1);

        bottom->setFixedHeight(26);
        layout->addWidget(bottom);
        auto *status = new QHBoxLayout(bottom);
        status->setContentsMargins(14,0,14,0);

        chrome = QString(R"(
            QFrame { border: none; background: #19191b; color: #a59f97; font: 10pt "DotMatrix Mono"; }
            QLabel#ink { color: %1; }
            QTabBar::tab { border: none; color: #a59f97; padding: 8px 10px; border-bottom: 2px solid transparent; }
            QTabBar::tab:selected { background: #28282a; color: %1; border-bottom-color: transparent; }
            QPushButton { background: transparent; border: none; color: #dedede; font-size: 16px; }
            QPushButton:hover { background: #353538; color: %1; }
        )");
        paintAccent(QColor(accent));
        auto ink = [](QString text) {
            auto *item = new QLabel(text);
            item->setTextFormat(Qt::PlainText);
            item->setObjectName("ink");
            item->setAttribute(Qt::WA_TransparentForMouseEvents);
            return item;
        };
        auto *brand = new QLabel(bar);
        brand->setFixedSize(24, 24);
        brand->setPixmap(QApplication::windowIcon().pixmap(QSize(24,24), devicePixelRatioF()));
        brand->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->addWidget(brand);
        row->addWidget(ink("K I Z A M I  "));
        tabs->setFont(QFont(monoFamily(), 10));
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
        stock = ink("● " + (standalone ? QStringLiteral("STANDALONE") : QStringLiteral("KŌKEI")));
        row->addWidget(stock);
        button("⚙", "Appearance Studio (Ctrl+,)", [this]{ toggleStudio(); });
        button("−", "Minimise", [this]{ showMinimized(); });
        button("□", "Maximise or restore", [this]{ isMaximized() ? showNormal() : showMaximized(); });
        button("×", "Close window", [this]{ close(); });
        status->addWidget(ink("● " + QFileInfo(shellPath).fileName().toUpper()));
        status->addStretch();
        status->addWidget(new QLabel("刻み / KIZAMI"));
        status->addStretch();
        status->addWidget(counter);

        connect(tabs, &QTabBar::currentChanged, this, &Kizami::activate);

        auto key = [this](QString sequence, auto fn) {
            auto *shortcut = new QShortcut(QKeySequence(sequence), this);
            connect(shortcut, &QShortcut::activated, this, fn);
        };
        key("Ctrl+Shift+N", [this]{
            QStringList args{qEnvironmentVariableIsEmpty("KOKEI_ROOT") ? "--standalone" : "--kokei", "--shell", shellPath};
            const auto dir=directory(current());
            if (QDir(dir).exists() && !dir.isEmpty()) args << "--working-directory" << dir;
            if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),args))
                QMessageBox::warning(this,"Kizami","Could not open a new window.");
        });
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
        key("Ctrl+Shift+F", [this]{ if (auto *s=selected(); s && s->active) { s->active->term->toggleShowSearchBar(); styleSearch(s->active); } });
        key("Ctrl++", [this]{ zoomFocused(1); });
        key("Ctrl+=", [this]{ zoomFocused(1); });
        key("Ctrl+-", [this]{ zoomFocused(-1); });
        key("Ctrl+0", [this]{ zoomFocused(0); });
        createStudio(root);
        pages->removeEventFilter(this);
        qApp->installEventFilter(this);
        key("Ctrl+,", [this]{ toggleStudio(); });
        key("Ctrl+Shift+M", [this]{ minimal->toggle(); });
        initialRoll();
        openSession();
        liveTheme();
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
    QStringList command;
    for (int i=1;i<argc;++i) {
        if (QByteArray(argv[i])=="-e") {
            for (int j=i+1;j<argc;++j) command << QString::fromLocal8Bit(argv[j]);
            if (command.isEmpty()) { qCritical("-e requires a command."); return 2; }
            argc=i; argv[i]=nullptr; break;
        }
        if (QByteArray(argv[i])=="--shell" || QByteArray(argv[i])=="--working-directory") ++i;
    }
    QApplication app(argc, argv);
    if (qEnvironmentVariableIsSet("KIZAMI_TRACE_SCROLL")) qInfo()<<"Kizami 013c scroll preview";
    app.setApplicationName("Kizami");
    app.setDesktopFileName("kizami");
    app.setWindowIcon(QIcon(":/branding/kizami.png"));
    app.setApplicationVersion("1.0.0-alpha.1");
    qputenv("TERM_PROGRAM", "Kizami");
    qputenv("TERM_PROGRAM_VERSION", "1.0.0-alpha.1");
    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addOption(QCommandLineOption("standalone","Ignore Kōkei and use normal shell startup."));
    cli.addOption(QCommandLineOption("kokei","Use the installed Kōkei session."));
    cli.addOption(QCommandLineOption("shell","Use a shell name or absolute executable path.","program"));
    cli.addOption(QCommandLineOption("working-directory","Initial terminal directory.","directory"));
    cli.addOption(QCommandLineOption("e","Execute command and remaining arguments (must be last option).","command"));
    cli.process(app);
    QString dir;
    if (cli.isSet("working-directory")) {
        dir=QDir(cli.value("working-directory")).absolutePath();
        if (!QFileInfo(dir).isDir()) { qCritical("Working directory does not exist."); return 2; }
    }
    if (!command.isEmpty()) {
        QString exe=command.first();
        if (!exe.contains('/')) exe=QStandardPaths::findExecutable(exe);
        else exe=QDir(dir.isEmpty()?QDir::currentPath():dir).absoluteFilePath(exe);
        if (!QFileInfo(exe).isFile() || !QFileInfo(exe).isExecutable()) { qCritical("Command is not executable."); return 2; }
        command[0]=exe;
    }
    if (cli.isSet("standalone") && cli.isSet("kokei")) cli.showHelp(2);
    qunsetenv("KIZAMI_STARTUP");
    qunsetenv("KIZAMI_FETCH");
    QString root=qEnvironmentVariable("KOKEI_ROOT");
    const auto installed=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                         + "/kairo-kokei-alpha1";
    if (root.isEmpty() && (cli.isSet("kokei") ||
         qEnvironmentVariable("NIRI_CONFIG")==installed+"/session/config.kdl" ||
         qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("kokei",Qt::CaseInsensitive)))
        root=installed;
    const QFileInfo rolls(root+"/rolls.py");
    const bool integrated=!cli.isSet("standalone") && QDir::isAbsolutePath(root)
        && !root.isEmpty() && rolls.isFile() && rolls.isReadable()
        && !QStandardPaths::findExecutable("python3").isEmpty();
    if (cli.isSet("kokei") && !integrated) {
        qCritical("Kōkei requires a readable rolls.py and Python 3. Check KOKEI_ROOT.");
        return 2;
    }
    if (integrated) qputenv("KOKEI_ROOT",QFile::encodeName(root));
    else for (auto key : {"KOKEI_ROOT","KOKEI_FRAME","KOKEI_STOCK","KOKEI_ACCENT","KOKEI_INK","KOKEI_BASE"})
        qunsetenv(key);
    QString requested=cli.value("shell");
    if (cli.isSet("shell")) {
        if (!requested.contains('/')) requested=QStandardPaths::findExecutable(requested);
        if (requested.isEmpty() || !QDir::isAbsolutePath(requested)) {
            qCritical("Shell not found. Give an executable name or absolute path.");
            return 2;
        }
    }
    const auto *account=getpwuid(getuid());
    const std::string login=account && account->pw_shell ? account->pw_shell : "";
    const auto fish=integrated ? QStandardPaths::findExecutable("fish") : QString();
    const auto shell=startup::selectShell(QFile::encodeName(requested).toStdString(),
        QFile::encodeName(fish).toStdString(),qgetenv("SHELL").toStdString(),login);
    if (shell.empty()) {
        qCritical("No usable shell. Try --shell /bin/sh.");
        return 2;
    }
    const QString program=QFile::decodeName(shell.c_str());
    qputenv("SHELL",QFile::encodeName(program));
    qunsetenv("KIZAMI_SOLID_CAPS");
    if (integrated && QFileInfo(program).fileName()=="fish" &&
        QFontDatabase::addApplicationFont(":/branding/caps.ttf") >= 0)
        qputenv("KIZAMI_SOLID_CAPS","1");
    Kizami window(program,dir,command);
    window.show();
    return app.exec();
}
