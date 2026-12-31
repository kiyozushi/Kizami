// Kizami 009 — Qt 6 / QTermWidget 6 / Linux / C++17
#include <QtWidgets>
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
        const QRectF track(width()-41,5,37,19);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked()?ink:QColor(underMouse()?"#56565d":"#414148"));
        p.drawRoundedRect(track,9.5,9.5);
        p.setBrush(isChecked()?QColor("#111114"):QColor("#efede7"));
        p.drawEllipse(QPointF(track.x()+9.5+18*position,track.center().y()),6.4,6.4);
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush); p.setPen(ink);
            p.drawRoundedRect(track.adjusted(-2,-2,2,2),12,12);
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
        QColor edge(property("accent").toString());
        if (!edge.isValid()) edge=QColor("#dedede");
        p.setPen(hasFocus()||underMouse()?edge:QColor("#393940"));
        p.setBrush(QColor("#26262b"));
        p.drawRoundedRect(rect().adjusted(1,1,-1,-1),5,5);
        int left=10;
        const auto icon=itemIcon(currentIndex());
        if (!icon.isNull()) { icon.paint(&p,8,9,16,16); left=30; }
        p.setPen(QColor("#eeeae3"));
        p.drawText(rect().adjusted(left,0,-25,0),Qt::AlignLeft|Qt::AlignVCenter,currentText());
        const int x=width()-16;
        p.setPen(QPen(edge,1.6));
        p.drawLine(x-4,15,x,19); p.drawLine(x,19,x+4,15);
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

    // The terminal display paints its own background. Invalidating just the
    // parent can skip opaque children, leaving stale pixels until new output.
    void applyOpacity(int percent) {
        const qreal alpha = qBound(40,percent,100)/100.0;
        term->setTerminalOpacity(alpha);
        term->update();
        const auto children = term->findChildren<QWidget *>();
        for (auto *w : children) w->update();
        update();
    }

    // Paint only the margin so the translucent terminal is not tinted twice.
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setClipRegion(QRegion(rect()).subtracted(QRegion(term->geometry())));
        painter.fillRect(rect(),surround);
        if (outline.isValid()) {
            painter.setPen(outline);
            painter.drawRect(rect().adjusted(0,0,-1,-1));
        }
    }
    Pane() : term(new QTermWidget(0, this)) {
        setObjectName("pane");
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
    QCheckBox *blink = nullptr, *bold = nullptr, *showStatus = nullptr, *reduced = nullptr;
    QCheckBox *minimal=nullptr;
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

    // Keep the live banner in ANSI bright blue (94), so existing cells can
    // follow a new palette without rewriting scrollback or sending input.
    void prepareStartup() {
        if (scheme == "Linux" || !scratch.isValid()) return;
        const auto source = qEnvironmentVariable("KIZAMI_STARTUP");
        if (source.isEmpty()) return;
        QFile script(source);
        if (!script.open(QIODevice::ReadOnly)) return;
        auto text = script.readAll();
        const auto start = text.indexOf("function kokei_fetch");
        if (start < 0) return;
        const auto end = text.indexOf("\nend",start);
        if (end < 0) return;
        auto body = text.mid(start,end-start);
        if (!body.contains("--logo-color-1") || !body.contains("--color-keys")) return;
        body.replace("set_color \"$KOKEI_ACCENT\"", "printf '\\e[94m'");
        body.replace("\"#$KOKEI_ACCENT\"", "'94'");
        body.replace("'38;5;241'", "'94'");
        body.replace("38;5;241m","94m");
        if (!body.contains("'94'")) {
            qWarning() << "Unrecognised Fastfetch options, retaining original script";
            return;
        }
        // The original command remains available if the title override fails.
        const QByteArray configPath="$KOKEI_ROOT/terminal/fetch.jsonc";
        if (body.contains(configPath) && prepareFetch()) {
            body.replace(configPath,"$KIZAMI_FETCH");
            body.replace("fastfetch ", "__kizami_fetch_live ");
            const QByteArray helper=R"FISH(function __kizami_fetch_live
    command fastfetch $argv
    or begin
        for n in (seq (count $argv))
            if test "$argv[$n]" = "$KIZAMI_FETCH"
                set argv[$n] "$KOKEI_ROOT/terminal/fetch.jsonc"
            end
        end
        command fastfetch $argv
    end
end
)FISH";
            body.prepend(helper);
        }
        text.replace(start,end-start,body);
        QSaveFile out(scratch.filePath("kizami-live.fish"));
        if (out.open(QIODevice::WriteOnly) && out.write(text)==text.size() && out.commit())
            qputenv("KIZAMI_STARTUP", QFile::encodeName(out.fileName()));
    }

    void paletteForRoll(const QString &highlight) {
        if (!scratch.isValid() || qEnvironmentVariableIsEmpty("KOKEI_ROOT")) return;
        auto rgb = [](const QColor &c) {
            return QString("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
        };
        QColor base(qEnvironmentVariable("KOKEI_BASE", "#101012"));
        QColor ink(qEnvironmentVariable("KOKEI_INK", "#fff8eb"));
        if (!base.isValid() || !ink.isValid()) return;
        background = base.name();
        const auto id = (highlight + background + ink.name()).remove('#');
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
                                     highlight,"#ff55ff","#55ffff","#ffffff"};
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
        scheme = path;
        for (int i=0; i<pages->count(); ++i) {
            auto *s = page(i);
            for (auto *p : s->leaves) {
                p->term->setColorScheme(scheme);
                p->applyOpacity(opacity->value());
                p->term->update();
            }
            refresh(s);
        }
    }

    // rolls.py's pkill is specific to Kitty's argv. Address only the Fish
    // child of each of our own terminals. Never signal a default handler.
    static void repaintFish(QTermWidget *term) {
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
        const int pid = term->getShellPID();
        if (pid <= 1) return;
        const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
        if (fd < 0) return;
        const QString base = QString("/proc/%1/").arg(pid);
        QFile args(base + "cmdline"), status(base + "status");
        if (QFileInfo(base + "exe").symLinkTarget() == "/usr/bin/fish" &&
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

    void finishTheme() {
        if (studio && studio->property("tint").toString()!=uiColor()) {
            studio->setProperty("tint",uiColor());
            styleStudio();
        }
        for (int i=0; i<pages->count(); ++i) {
            auto *s = page(i);
            const QString handles="QSplitter::handle { background: #2a2a2d; }"
                              "QSplitter::handle:hover { background: " + uiColor() + "; }";
            if (s->styleSheet()!=handles) s->setStyleSheet(handles);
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
        const bool changed = !previous.isEmpty() ||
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
        if (next == QColor(accent) || qEnvironmentVariableIntValue("KIZAMI_REDUCED_MOTION")) {
            paintAccent(next);
            finishTheme();
        } else {
            fade.setStartValue(QColor(accent));
            fade.setEndValue(next);
            fade.start();
        }
    }

    void readRoll() {
        if (closing) return;
        if (reader.state()!=QProcess::NotRunning) { again=true; return; }
        again=false;
        reader.start("/usr/bin/python3", QStringList{rollScript, "env"});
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
        if (flush.isActive()) { flush.stop(); storeStudio(); }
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
            term->setArgs(QStringList{"--no-config", "-C", "source \"$KIZAMI_STARTUP\" # KIZAMI_LIVE_V1"});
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
        s->setStyleSheet("QSplitter::handle { background: #2a2a2d; }"
                         "QSplitter::handle:hover { background: " + uiColor() + "; }");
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
    bool eventFilter(QObject *object, QEvent *e) override {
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
        QFont f(family->currentFont().family(),points->value());
        f.setStyleHint(QFont::Monospace);
        f.setFixedPitch(true);
        f.setBold(bold->isChecked());
        if (t->property("studioFont").toString()!=f.toString()) {
            t->setTerminalFont(f);
            t->setProperty("studioFont",f.toString());
        }
        const int m = qMax(1,inset->value());
        p->layout()->setContentsMargins(m,m,m,m);
        p->applyOpacity(opacity->value());
        using Shape = Konsole::Emulation::KeyboardCursorShape;
        t->setKeyboardCursorShape(cursor->currentIndex()==1 ? Shape::BlockCursor :
                                  cursor->currentIndex()==2 ? Shape::UnderlineCursor : Shape::IBeamCursor);
        t->setBlinkingCursor(blink->isChecked());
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
        prefs.setValue("padding",inset->value());
        prefs.setValue("opacity",opacity->value());
        prefs.setValue("cursor",cursor->currentIndex());
        prefs.setValue("blink",blink->isChecked());
        prefs.setValue("status",showStatus->isChecked());
        prefs.setValue("accent",tint->currentIndex());
        prefs.setValue("customHex",customHex);
        prefs.setValue("minimal",minimal->isChecked());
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
        family->setCurrentFont(QFont(value("font",QStringLiteral("DotMatrix Mono")).toString()));
        points->setValue(value("points",12).toInt());
        bold->setChecked(value("bold",false).toBool());
        inset->setValue(value("padding",18).toInt());
        opacity->setValue(value("opacity",100).toInt());
        cursor->setCurrentIndex(qBound(0,value("cursor",0).toInt(),2));
        blink->setChecked(value("blink",true).toBool());
        showStatus->setChecked(value("status",true).toBool());
        minimal->setChecked(value("minimal",false).toBool());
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
        for (auto *item : {cursor,tint}) {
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
          QComboBox QAbstractItemView {background:#242427; color:#eeeae3; selection-background-color:#47474c;}
          QPushButton:hover,QPushButton:focus,QComboBox:focus,QSpinBox:focus {border-color:%1;}
          QPushButton#done {background:%1; color:%2; font-weight:bold;}
          QSlider::groove:horizontal {background:#414148; height:4px; border-radius:2px;}
          QSlider::sub-page:horizontal {background:%1; border-radius:2px;}
          QSlider::handle:horizontal {background:%1; width:12px; margin:-4px 0; border-radius:6px;}
          QCheckBox {spacing:9px; min-height:22px;}
          QCheckBox::indicator {width:14px; height:14px; border:1px solid #77777d; border-radius:3px;}
          QCheckBox::indicator:checked {background:%1; border-color:%1;}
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
        family=new QFontComboBox;
        family->setAccessibleName("Terminal font");
        family->setFontFilters(QFontComboBox::MonospacedFonts);
        family->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        family->setMinimumContentsLength(12);
        list->addWidget(family);
        connect(family,&QFontComboBox::currentFontChanged,this,changed);
        points=spin("Font size",7,32," pt");
        bold=check("Bold text");

        section("02 / SURFACE");
        inset=slider("Pane padding",1,40," px");
        opacity=slider("Background opacity",40,100,"%");
        tint=new StudioChoice;
        tint->addItem("Follow roll",QString());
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
    Kizami() {
        setWindowTitle("Kizami");
        setWindowFlag(Qt::FramelessWindowHint);
        resize(1100, 700);
        accent = qEnvironmentVariable("KOKEI_ACCENT", "dedede");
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
        stock = ink("● " + qEnvironmentVariable("KOKEI_STOCK","Carbon").toUpper());
        row->addWidget(stock);
        button("⚙", "Appearance Studio (Ctrl+,)", [this]{ toggleStudio(); });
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
        createStudio(root);
        key("Ctrl+,", [this]{ toggleStudio(); });
        key("Ctrl+Shift+M", [this]{ minimal->toggle(); });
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
