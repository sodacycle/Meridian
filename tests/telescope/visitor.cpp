#include "syntheticfits.h"

#include <QApplication>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QNetworkProxy>
#include <QPointer>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStorageInfo>
#include <QThread>
#include <QTimer>
#include <QtTest>
#include <functional>
#include <sys/statvfs.h>

namespace {

const bool kReal = qEnvironmentVariableIsSet("MERIDIAN_REAL_TELESCOPE");
qint64 freeRoom = 43484053504;
int faults = 0;
qint64 longest = 0;
QString lastStep;

QString home(const QString &below = {}) { return QDir::homePath() + (below.isEmpty() ? QString() : '/' + below); }

QString scope()
{
    return kReal ? qEnvironmentVariable("MERIDIAN_REAL_TELESCOPE")
                 : qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/gvfs/smb-share:server=seestar,share=emmc images");
}

void say(const QString &text) { fprintf(stderr, "%s\n", qPrintable(text)); }
void fault(const QString &text)
{
    ++faults;
    say("FAULT after '" + lastStep + "': " + text);
}

void spin(int ms)
{
    QElapsedTimer all;
    all.start();
    do {
        QElapsedTimer one;
        one.start();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        longest = qMax(longest, one.elapsed());
        QThread::msleep(1);
    } while (all.elapsed() < ms);
}

QQuickWindow *window()
{
    for (QWindow *one : QGuiApplication::topLevelWindows())
        if (auto *quick = qobject_cast<QQuickWindow *>(one); quick && quick->title() == "Meridian" && quick->inherits("QQuickApplicationWindow")) return quick;
    return nullptr;
}

QVariant js(const QString &code)
{
    QQuickWindow *at = window();
    if (!at) { fault("no window for " + code); return {}; }
    QQmlExpression expression(qmlContext(at), at, code);
    QVariant value = expression.evaluate();
    if (expression.hasError()) fault(code + ": " + expression.error().toString());
    return value;
}

QString text(const QString &code) { return js(code).toString(); }
void check(const QString &code) { if (!js(code).toBool()) fault("not true: " + code); }
void same(const QString &code, const QVariant &wanted)
{
    if (const QVariant is = js(code); is.toString() != wanted.toString()) fault(code + " is '" + is.toString() + "', should be '" + wanted.toString() + '\'');
}

bool until(int ms, const QString &code, const std::function<void()> &every = {})
{
    QElapsedTimer all;
    all.start();
    while (!js(code).toBool()) {
        if (all.elapsed() > ms) { fault(QString("waited %1 s for %2").arg(ms / 1000.0).arg(code)); return false; }
        if (every) every();
        spin(5);
    }
    return true;
}

void step(const QString &name) { lastStep = name; say("STEP " + name); }

void each(QQuickItem *item, const std::function<void(QQuickItem *)> &visit)
{
    if (!item || !item->isVisible() || item->opacity() == 0) return;
    visit(item);
    for (QQuickItem *child : item->childItems()) each(child, visit);
}

QStringList shown()
{
    QStringList texts;
    if (window()) each(window()->contentItem(), [&](QQuickItem *item) {
        if (item->inherits("QQuickText") && !item->property("text").toString().isEmpty()) texts << item->property("text").toString();
    });
    return texts;
}

bool on(const QString &words)
{
    const QStringList texts = shown();
    return std::any_of(texts.begin(), texts.end(), [&](const QString &one) { return one.contains(words); });
}
void sees(const QString &words)   { for (int i = 0; i < 40 && !on(words); ++i) spin(25); if (!on(words)) fault("not on screen: " + words); }
void unseen(const QString &words) { for (int i = 0; i < 40 && on(words); ++i) spin(25); if (on(words)) fault("still on screen: " + words); }

QQuickItem *control(const QString &name)
{
    QQuickItem *found = nullptr;
    if (window()) each(window()->contentItem(), [&](QQuickItem *item) {
        if (item->objectName() == name || (item->inherits("QQuickAbstractButton") && item->property("text").toString().remove('&') == name)) found = item;
    });
    return found;
}

void press(const QString &name)
{
    QPointer<QQuickItem> item;
    for (int i = 0; i < 60 && !(item && item->isEnabled()); ++i) { item = control(name); spin(20); }
    if (!item) { fault("no button " + name); return; }
    if (!item->isEnabled()) { fault("greyed out: " + name); return; }
    const auto middle = [&item] { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)); };
    for (int still = 0, tries = 0; still < 3 && tries < 60; ++tries) {
        for (QQuickItem *above = item->parentItem(); above; above = above->parentItem()) {
            if (!above->inherits("QQuickFlickable")) continue;
            const double y = item->mapToItem(above, QPointF(0, item->height() / 2)).y();
            if (y < 10 || y > above->height() - 10) {
                above->setProperty("contentY", qBound(0.0, above->property("contentY").toDouble() + y - above->height() / 2,
                                                      qMax(0.0, above->property("contentHeight").toDouble() - above->height())));
                still = 0;
            }
        }
        const QPointF before = middle();
        spin(20);
        if (!item) { fault("gone before it was pressed: " + name); return; }
        still = middle() == before ? still + 1 : 0;
    }
    QTest::mouseClick(item->window(), Qt::LeftButton, {}, middle().toPoint());
    spin(60);
}

void greyed(const QString &name, const QString &reason)
{
    spin(60);
    QQuickItem *item = control(name);
    if (!item) { fault("no button " + name); return; }
    if (item->isEnabled()) fault("should be greyed out: " + name);
    const QVariant tip = item->property("tip");
    if (tip.isValid() && !tip.toString().contains(reason)) fault(name + " says '" + tip.toString() + "', should say '" + reason + '\'');
}

void picture(const QString &name)
{
    if (qEnvironmentVariableIsSet("MERIDIAN_PICTURES") && window()) window()->grabWindow().save(home("pictures/" + qEnvironmentVariable("MERIDIAN_VISIT") + '-' + name + ".png"));
}

bool isThere() { return QFileInfo(scope() + "/MyWorks").isDir(); }
void plug(bool in, bool wait = true)
{
    step(in ? "telescope comes" : "telescope goes");
    if (kReal) {
        QFile::remove(home("ctl/have"));
        QFile want(home("ctl/want.new"));
        if (want.open(QIODevice::WriteOnly)) want.write(in ? "in" : "out");
        want.close();
        QFile::rename(home("ctl/want.new"), home("ctl/want"));
        for (int i = 0; i < 2000 && !QFile::exists(home("ctl/have")); ++i) QThread::msleep(2);
    } else {
        QDir().mkpath(QFileInfo(scope()).path());
        if (in != isThere()) QDir().rename(in ? home("away") : scope(), in ? scope() : home("away"));
    }
    if (in != isThere()) fault("the test could not move the telescope");
    if (wait) until(8000, in ? "seestarService.hasMyWorks" : "!seestarService.connected && !seestarService.hasMyWorks");
    spin(100);
}

QStringList filesIn(const QString &folder, const QStringList &names)
{
    QStringList files;
    QDirIterator it(folder, names, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) files << QDir(folder).relativeFilePath(it.next());
    files.sort();
    return files;
}
int photosThere() { return filesIn(scope() + "/MyWorks", { "*.fit" }).size(); }

void put(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) fault("could not write " + path);
}

void age(const QString &folder)
{
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (file.open(QIODevice::ReadWrite)) file.setFileTime(QDateTime::currentDateTime().addDays(-3), QFileDevice::FileModificationTime);
    }
}

void photos(const QString &folder, const QString &object, const QString &mosaic, int count, int size)
{
    for (int i = 0; i < count; ++i) {
        SyntheticFits::Frame frame;
        frame.object = object;
        frame.width = frame.height = size;
        frame.starCount = size > 100 ? 45 : 2;
        frame.noiseSeed = quint32(qHash(object + mosaic) + i);
        frame.shiftX = i % 3;
        frame.dateObs = QString("2026-01-%1T04:%2:%3.541225").arg(10 + i / 3600, 2, 10, QChar('0')).arg(i / 60 % 60, 2, 10, QChar('0')).arg(i % 60, 2, 10, QChar('0'));
        const QString name = QString("%1/%2%3_sub/Light_%4%2_10.0s_LP_202601%5-04%6%7").arg(folder, object, mosaic.isEmpty() ? "" : "_mosaic", mosaic)
            .arg(10 + i / 3600, 2, 10, QChar('0')).arg(i / 60 % 60, 2, 10, QChar('0')).arg(i % 60, 2, 10, QChar('0'));
        SyntheticFits::write(name + ".fit", frame);
        put(name + ".jpg", "a picture of " + name.toUtf8());
        put(name + "_thn.jpg", "small " + name.toUtf8());
    }
}

void makeTelescope(int many)
{
    if (kReal || QFileInfo::exists(home("away")) || isThere()) return;
    const QString works = home("away/MyWorks");
    photos(works, "M 42", {}, 8, 320);
    photos(works, "M 42", "mosaic_", 3, 120);
    photos(works, "NGC 2244 Satellite Cluster", {}, 3, 120);
    photos(works, "M 31", {}, many, 40);
    put(works + "/Planetary_video/2026-01-14-213000-Jupiter-RAW.avi", "film");
    put(works + "/Planetary_video/2026-01-14-213000-Jupiter-RAW.avi.txt", "notes");
    QDir().mkpath(home("away/batch_stack_tmp"));
    age(works);
}

void ready(const QString &from)
{
    js("shell.go('ready')");
    js("shell.readyPage.from = '" + from + "'");
    if (from == "telescope") js("shell.readyPage.destination = '" + home("photos/MyWorks") + "'");
    spin(60);
}

void calm()
{
    if (text("window.page") != "") fault("another screen is open: " + text("window.page"));
    if (on("That did not work")) fault("an error is standing: " + text("shell.readyPage.problem"));
}

void walk(bool with)
{
    for (const bool advanced : { false, true }) {
        js(QString("shell.setAdvanced(%1)").arg(advanced ? "true" : "false"));
        QStringList names = text("shell.pages.filter(function(p) { return appSettings.advanced || !p.advanced }).map(function(p) { return p.key }).join(' ')").split(' ');
        for (const QString &name : names + QStringList { "settings", "help" }) {
            step(QString(advanced ? "advanced " : "simple ") + name);
            js("shell.go('" + name + "')");
            spin(150);
            same("shell.page", name);
            calm();
            static const QRegularExpression broken("%L?[0-9]|undefined|\\bNaN\\b|\\[object");
            for (const QString &one : shown()) {
                if (one.contains(broken)) fault(name + " shows '" + one.left(120) + '\'');
                if (!with && one.contains("Seestar is connected") && !one.contains("when") && !one.contains("while") && !one.contains("When")) fault(name + " says '" + one.left(120) + '\'');
            }
        }
    }
    js("shell.setAdvanced(false)");
}

QString result(const QString &name) { return text("photoIntake.result." + name); }

void copySome(int files)
{
    ready("telescope");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    press("startIntake");
    until(60000, QString("photoIntake.done >= %1 || !photoIntake.working").arg(files));
}

void takeLibrary()
{
    copySome(kReal ? 60 : 30);
    js("photoIntake.cancel()");
    until(20000, "!photoIntake.working && !scanner.running");
    js("photoIntake.start('', '" + home("photos/MyWorks") + "', 'separate', true)");
    until(60000, "!photoIntake.working && !scanner.running");
    same("photoIntake.result.failed", 0);
}

void compareCopies()
{
    int wrong = 0, seen = 0;
    for (const QString &base : { home("photos/MyWorks"), home("photos/MyWorks JPEGs") })
        for (const QString &file : filesIn(base, { "*.fit", "*.jpg", "*.part" })) {
            QString own = file;
            own.remove("lights/");
            QFile here(base + '/' + file), there(scope() + "/MyWorks/" + own);
            ++seen;
            if (!here.open(QIODevice::ReadOnly) || !there.open(QIODevice::ReadOnly) || here.readAll() != there.readAll()) { ++wrong; say("differs: " + QFileInfo(file).suffix()); }
        }
    say(QString("COMPARED %1 copies, %2 wrong").arg(seen).arg(wrong));
    if (wrong || !seen) fault("copies differ from the telescope");
}

void startWithout()
{
    check("!seestarService.connected && !seestarService.hasMyWorks");
    calm();
    walk(false);
    step("objects without");
    js("shell.go('objects')");
    sees("Have a Seestar? Connect it to this computer");
    unseen("Your Seestar is connected.");
    step("folders without");
    js("shell.go('folders')");
    sees("Not connected");
    step("ready without");
    js("shell.go('ready')");
    same("shell.readyPage.from", "computer");
    sees("Let's get your photos ready");
    sees("Not connected yet");
    greyed("startIntake", "Choose a folder first");
    picture("computer");
    press("fromTelescope");
    sees("Connect your Seestar");
    greyed("startIntake", "Connect your telescope first");
    check("!photoIntake.looking && !photoIntake.working");
    picture("telescope");
    press("fromComputer");
    sees("Let's get your photos ready");
    calm();
}

void startWith()
{
    until(8000, "seestarService.hasMyWorks");
    same("seestarService.mountPath", scope());
    walk(true);
    js("shell.go('objects')");
    sees("Your Seestar is connected.");
    js("shell.go('folders')");
    sees("Connected, ");
    ready("telescope");
    sees("Your Seestar is connected");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    same("photoIntake.found.photos", photosThere());
    check("shell.readyPage.canStart");
    picture("ready");
}

void sortHereWithout()
{
    photos(home("photos/MyWorks"), "M 42", {}, 6, 320);
    age(home("photos"));
    ready("computer");
    js("shell.readyPage.computerFolder = '" + home("photos/MyWorks") + "'");
    until(20000, "!photoIntake.looking && photoIntake.found.photos === 6");
    press("startIntake");
    until(30000, "!photoIntake.working && photoIntake.result.sorted === 6 && !scanner.running");
    sees("Ready for stacking");
    calm();
    step("settings and planning without");
    js("shell.go('plan')");
    spin(300);
    js("shell.go('settings')");
    spin(200);
    calm();
}

void arrivesOnReady()
{
    js("shell.go('ready')");
    sees("Let's get your photos ready");
    js("shell.readyPage.destination = '" + home("photos/MyWorks") + "'");
    plug(true);
    same("shell.readyPage.from", "telescope");
    sees("Your Seestar is connected");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    same("photoIntake.found.photos", photosThere());
    check("shell.readyPage.canStart");
    calm();
}

void choiceStaysWhileItSaves()
{
    photos(home("photos/MyWorks"), "M 42", {}, 4, 120);
    until(8000, "seestarService.hasMyWorks");
    js("shell.go('ready')");
    press("fromComputer");
    js("shell.readyPage.computerFolder = '" + home("photos/MyWorks") + "'");
    until(20000, "!photoIntake.looking && photoIntake.found.photos === 4");
    step("the telescope saves a photo");
    freeRoom -= 5000000;
    until(8000, QString("seestarService.freeBytes === %1").arg(freeRoom));
    spin(200);
    same("shell.readyPage.from", "computer");
    same("photoIntake.found.photos", 4);
}

void arrivesElsewhere()
{
    for (const char *page : { "objects", "plan", "settings", "stack" }) {
        js(QString("shell.go('%1')").arg(page));
        spin(200);
        plug(true);
        spin(300);
        same("shell.page", page);
        if (page == QLatin1String("objects")) sees("Your Seestar is connected.");
        calm();
        plug(false);
        same("shell.page", page);
        if (page == QLatin1String("objects")) unseen("Your Seestar is connected.");
        calm();
    }
    plug(true);
    js("shell.go('ready')");
    same("shell.readyPage.from", "telescope");
}

void arrivesDuringAQuestion()
{
    photos(home("photos/MyWorks"), "M 42", {}, 4, 120);
    age(home("photos"));
    js("shell.askLocation()");
    spin(300);
    const QString before = shown().join('\n');
    plug(true);
    spin(300);
    for (const QString &line : before.split('\n')) if (line.contains("location", Qt::CaseInsensitive) && !on(line)) fault("the question lost its text: " + line);
    plug(false);
    if (auto *close = control("Cancel")) press(close->property("text").toString());
    spin(300);
    step("the JPEG question for photos on this computer");
    ready("computer");
    js("shell.readyPage.computerFolder = '" + home("photos/MyWorks") + "'");
    js("shell.readyPage.destination = '" + home("other/MyWorks") + "'");
    until(20000, "!photoIntake.looking && photoIntake.found.photos === 4");
    press("jpegsTrash");
    press("startIntake");
    sees("Do without the JPEGs?");
    plug(true);
    spin(300);
    picture("question");
    sees("Do without the JPEGs?");
    {
        same("shell.readyPage.from", "computer");
        press("Yes, continue");
        until(30000, "!photoIntake.working && photoIntake.result.photosFolder !== undefined");
        same("photoIntake.result.copied", 0);
        same("photoIntake.result.sorted", 4);
    }
    if (QFileInfo::exists(home("other/MyWorks"))) fault("it copied from the telescope although the answer was about this computer");
}

void leavesDuringAQuestion()
{
    until(8000, "seestarService.hasMyWorks");
    put(home("photos/MyWorks/M 42_sub/mine.jpg"), "mine");
    SyntheticFits::write(home("photos/MyWorks/M 42_sub/Light_M 42_10.0s_1.fit"), {});
    age(home("photos"));
    ready("telescope");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    press("jpegsTrash");
    press("startIntake");
    sees("Do without the JPEGs?");
    plug(false);
    spin(300);
    unseen("Do without the JPEGs?");
    spin(500);
    until(20000, "!photoIntake.working");
    if (!QFileInfo::exists(home("photos/MyWorks/M 42_sub/mine.jpg"))) fault("the telescope was gone, yet JPEGs on this computer went to the Trash");
    sees("Connect your Seestar");
    greyed("startIntake", "Connect your telescope first");
}

void leavesUnnoticedBeforeYes()
{
    until(8000, "seestarService.hasMyWorks");
    put(home("photos/MyWorks/M 42_sub/mine.jpg"), "mine");
    SyntheticFits::write(home("photos/MyWorks/M 42_sub/Light_M 42_10.0s_1.fit"), {});
    age(home("photos"));
    ready("telescope");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    press("jpegsTrash");
    press("startIntake");
    sees("Do without the JPEGs?");
    plug(false, false);
    press("Yes, continue");
    until(20000, "!photoIntake.working");
    until(8000, "!seestarService.connected");
    spin(300);
    if (!QFileInfo::exists(home("photos/MyWorks/M 42_sub/mine.jpg"))) fault("JPEGs on this computer went to the Trash without the telescope");
    greyed("startIntake", "Connect your telescope first");
}

void arrivesWhileSorting()
{
    photos(home("photos/MyWorks"), "M 81", {}, 900, 40);
    age(home("photos"));
    ready("computer");
    js("shell.readyPage.computerFolder = '" + home("photos/MyWorks") + "'");
    until(20000, "!photoIntake.looking && photoIntake.found.photos === 900");
    press("startIntake");
    until(20000, "photoIntake.done > 5 || !photoIntake.working");
    check("photoIntake.working");
    plug(true, false);
    until(60000, "!photoIntake.working && !scanner.running");
    until(8000, "seestarService.hasMyWorks");
    same("photoIntake.result.sorted", 900);
    same("photoIntake.result.failed", 0);
    same("photoIntake.result.copied", 0);
    sees("Ready for stacking");
    same("shell.readyPage.from", "computer");
    calm();
}

void leavesIdle()
{
    until(8000, "seestarService.hasMyWorks");
    ready("telescope");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    plug(false);
    sees("Connect your Seestar");
    greyed("startIntake", "Connect your telescope first");
    unseen("photos of");
    calm();
    plug(true);
    sees("Your Seestar is connected");
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    check("shell.readyPage.canStart");
    step("shows the photos of the telescope");
    js("shell.addSeestarFolder()");
    js("scanner.scanDirectories()");
    until(120000, "!scanner.running && metadataModel.totalCount > 0");
    js("shell.go('objects')");
    spin(400);
    plug(false);
    until(20000, "scanner.directories.length === 0 && metadataModel.totalCount === 0");
    sees("Your photos will appear here");
    calm();
}

void leavesWhileCounting()
{
    until(8000, "seestarService.hasMyWorks");
    ready("telescope");
    until(60000, "!photoIntake.looking");
    js("photoIntake.look(shell.readyPage.source, shell.readyPage.photosFolder)");
    plug(false, false);
    until(20000, "!photoIntake.looking");
    until(8000, "!seestarService.hasMyWorks");
    spin(300);
    sees("Connect your Seestar");
    unseen("Counting your photos");
    calm();
    plug(true);
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    same("photoIntake.found.photos", photosThere());
    calm();
}

void leavesWhileCopying()
{
    until(8000, "seestarService.hasMyWorks");
    copySome(kReal ? 40 : 60);
    check("photoIntake.working");
    plug(false, false);
    until(20000, "!photoIntake.working");
    sees("The telescope was disconnected. Everything copied so far is safe.");
    until(8000, "!seestarService.hasMyWorks");
    spin(3000);
    sees("The telescope was disconnected. Everything copied so far is safe.");
    picture("gone");
    js("shell.go('objects')");
    spin(200);
    js("shell.go('ready')");
    sees("The telescope was disconnected. Everything copied so far is safe.");
    if (!filesIn(home("photos"), { "*.part" }).isEmpty()) fault("a half file is left");
    plug(true);
    until(60000, "!photoIntake.looking && photoIntake.found.photos > 0");
    unseen("The telescope was disconnected");
    calm();
    compareCopies();
    step("carries on");
    const int had = filesIn(home("photos"), { "*.fit", "*.jpg" }).size();
    press("startIntake");
    if (kReal) {
        until(60000, "photoIntake.done > 40");
        js("photoIntake.cancel()");
        until(20000, "!photoIntake.working");
        if (result("skipped").toInt() + 1 < had) fault("copied again what was already there");
    } else {
        until(120000, "!photoIntake.working && !scanner.running");
        same("photoIntake.result.failed", 0);
        same("photoIntake.result.skipped", had);
        same("metadataModel.totalCount", photosThere());
    }
    compareCopies();
}

void leavesWhileReading()
{
    until(8000, "seestarService.hasMyWorks");
    js("shell.addSeestarFolder()");
    js("shell.go('objects')");
    js("scanner.scanDirectories()");
    check("scanner.running");
    plug(false, false);
    until(30000, "!scanner.running");
    until(8000, "!seestarService.hasMyWorks");
    until(20000, "scanner.directories.length === 0 && metadataModel.totalCount === 0");
    sees("Your photos will appear here");
    for (const QString &one : shown()) if (one.contains("damaged", Qt::CaseInsensitive) || one.contains("could not be read", Qt::CaseInsensitive)) fault("it calls the photos bad: " + one);
    calm();
}

void leavesWhileCopyingByItself()
{
    until(8000, "seestarService.hasMyWorks");
    js("appSettings.astroFolder = '" + home("photos/MyWorks") + "'");
    js("shell.go('objects')");
    js("appSettings.seestarKeepUp = true");
    until(60000, "photoIntake.done > 20");
    plug(false, false);
    until(20000, "!photoIntake.working");
    until(8000, "!seestarService.hasMyWorks");
    spin(300);
    same("shell.page", "objects");
    calm();
    plug(true, false);
    until(20000, "photoIntake.working");
    if (kReal) {
        until(60000, "photoIntake.done > 20");
        js("appSettings.seestarKeepUp = false");
        js("photoIntake.cancel()");
        until(20000, "!photoIntake.working");
    } else {
        until(120000, "!photoIntake.working && !scanner.running");
        same("photoIntake.result.failed", 0);
        same("metadataModel.totalCount", photosThere());
    }
    compareCopies();
}

int jpegsHere() { return filesIn(home("photos"), { "*.jpg" }).size(); }

void copyByItself(const QString &choice)
{
    until(8000, "seestarService.hasMyWorks");
    js("appSettings.jpegChoice = '" + choice + "'");
    js("appSettings.astroFolder = '" + home("photos/MyWorks") + "'");
    js("shell.go('objects')");
    js("appSettings.seestarKeepUp = true");
    until(60000, "photoIntake.result.copied > 0 && !photoIntake.working && !scanner.running");
    same("photoIntake.result.failed", 0);
    same("photoIntake.result.jpegsTrashed", 0);
    same("shell.page", "objects");
}

void copyAgain(const QString &object)
{
    photos(scope() + "/MyWorks", object, {}, 1, 40);
    age(scope());
    js("appSettings.seestarKeepUp = false");
    js("appSettings.seestarKeepUp = true");
    until(60000, "photoIntake.result.copied === 1 && !photoIntake.working && !scanner.running");
}

void leaveJpegs()
{
    put(home("photos/MyWorks JPEGs/M 42_sub/Light_old_1.jpg"), QByteArray(1500000, 'a'));
    put(home("photos/MyWorks JPEGs/M 42_sub/Light_old_2.jpg"), QByteArray(1500000, 'b'));
    put(home("photos/MyWorks/M 42_sub/party.jpg"), "family");
    put(home("photos/MyWorks/Holiday/beach.jpg"), "family");
}

void offersTheTrash()
{
    const int there = filesIn(scope(), { "*" }).size();
    leaveJpegs();
    copyByItself("trash");
    same("metadataModel.totalCount", photosThere());
    if (jpegsHere() != 4) fault("JPEGs were copied or moved without a question");
    sees("2 JPEGs you don't need take up 3 MB.");
    unseen("Move the JPEGs to the Trash?");
    picture("offer");
    for (const char *name : { "trashLeftJpegs", "keepLeftJpegs" })
        if (auto *item = control(name); !item || item->property("tip").toString().isEmpty()) fault(QString("no explanation on ") + name);

    step("says no to the question");
    press("trashLeftJpegs");
    sees("Move the JPEGs to the Trash?");
    sees("2 JPEGs in your folders will be moved.");
    picture("question");
    press("Cancel");
    unseen("Move the JPEGs to the Trash?");
    if (jpegsHere() != 4) fault("Cancel moved something");
    sees("2 JPEGs you don't need");

    step("not now");
    press("keepLeftJpegs");
    unseen("JPEGs you don't need");
    copyAgain("M 13");
    unseen("JPEGs you don't need");
    if (jpegsHere() != 4) fault("Not now moved something");

    step("new ones");
    put(home("photos/MyWorks JPEGs/M 42_sub/Light_old_3.jpg"), "c");
    copyAgain("M 15");
    sees("3 JPEGs you don't need");
    js("appSettings.jpegChoice = 'separate'");
    unseen("JPEGs you don't need");
    js("appSettings.jpegChoice = 'trash'");

    step("says yes");
    press("trashLeftJpegs");
    press("trashJpegsYes");
    until(20000, "!photoIntake.trashing && !shell.leftJpegs");
    sees("3 JPEGs in the Trash");
    unseen("JPEGs you don't need");
    if (jpegsHere() != 2) fault("something else is in the Trash, or a JPEG stayed");
    for (const char *family : { "photos/MyWorks/M 42_sub/party.jpg", "photos/MyWorks/Holiday/beach.jpg" })
        if (!QFileInfo::exists(home(family))) fault(QString("a family picture is gone: ") + family);
    if (filesIn(scope(), { "*" }).size() != there + 6) fault("the telescope was changed");
    copyAgain("M 27");
    unseen("JPEGs you don't need");
    calm();
}

void leavesDuringTheOffer()
{
    leaveJpegs();
    copyByItself("trash");
    press("trashLeftJpegs");
    sees("Move the JPEGs to the Trash?");
    plug(false);
    unseen("Move the JPEGs to the Trash?");
    spin(300);
    if (jpegsHere() != 4) fault("JPEGs went to the Trash although the telescope was gone");
    step("without the telescope");
    sees("2 JPEGs you don't need");
    press("trashLeftJpegs");
    press("trashJpegsYes");
    until(20000, "!photoIntake.trashing && !shell.leftJpegs");
    if (jpegsHere() != 2) fault("the wrong files are in the Trash");
    calm();
}

void leavesUnnoticedDuringTheOffer()
{
    leaveJpegs();
    copyByItself("trash");
    press("trashLeftJpegs");
    sees("Move the JPEGs to the Trash?");
    plug(false, false);
    press("trashJpegsYes");
    until(20000, "!photoIntake.trashing");
    until(8000, "!seestarService.connected");
    spin(300);
    unseen("Move the JPEGs to the Trash?");
    if (jpegsHere() != 4) fault("JPEGs went to the Trash although the telescope was gone");
    sees("2 JPEGs you don't need");
    calm();
}

void copiesJpegsByItself()
{
    copyByItself("separate");
    const int there = filesIn(scope(), { "*.jpg" }).size();
    if (filesIn(home("photos/MyWorks JPEGs"), { "*.jpg" }).size() != there) fault("the JPEGs are not in their own folder");
    if (!filesIn(home("photos/MyWorks"), { "*.jpg" }).isEmpty()) fault("JPEGs are next to the photos");
    unseen("you don't need");
    calm();
}

void choosesNoJpegs()
{
    until(8000, "seestarService.hasMyWorks");
    ready("telescope");
    same("shell.readyPage.jpegs", "separate");
    press("jpegsTrash");
    same("appSettings.jpegChoice", "trash");
}

void stillNoJpegs()
{
    ready("telescope");
    same("shell.readyPage.jpegs", "trash");
    if (auto *item = control("jpegsTrash"); !item || !item->property("checked").toBool()) fault("the page shows another choice");
    press("jpegsSeparate");
    same("appSettings.jpegChoice", "separate");
}

void arrivesWithBothOn()
{
    js("appSettings.astroFolder = '" + home("photos/MyWorks") + "'");
    js("appSettings.seestarAutoImport = true");
    js("appSettings.seestarKeepUp = true");
    js("shell.go('objects')");
    calm();
    plug(true);
    until(40000, "photoIntake.working || photoIntake.result.copied > 0");
    same("shell.page", "ready");
    until(40000, "photoIntake.done > 20 || photoIntake.result.copied > 0");
    js("appSettings.seestarKeepUp = false");
    js("photoIntake.cancel()");
    until(20000, "!photoIntake.working && !scanner.running");
    compareCopies();
}

void comesBackAfterTheWelcome()
{
    until(8000, "seestarService.hasMyWorks");
    js("window.entered = false");
    spin(200);
    js("window.entered = true");
    spin(500);
    js("appSettings.seestarAutoImport = true");
    js("shell.readyPage.destination = '" + home("photos/MyWorks") + "'");
    js("shell.go('ready')");
    until(20000, "!photoIntake.looking && photoIntake.found.photos > 0");
    for (int i = 0; i < 2; ++i) {
        plug(false);
        plug(true);
        until(20000, "!photoIntake.looking && photoIntake.found.photos > 0");
        same("photoIntake.found.photos", photosThere());
        check("shell.readyPage.canStart");
    }
    calm();
}

void copiesStayUsable()
{
    until(8000, "seestarService.hasMyWorks");
    takeLibrary();
    plug(false);
    const int here = filesIn(home("photos/MyWorks"), { "Light_*.fit" }).size();
    js("shell.go('objects')");
    until(30000, QString("!scanner.running && metadataModel.totalCount === %1").arg(here));
    same("scanner.directories.join()", home("photos/MyWorks"));
    const QString object = text("shell.gallery.data(shell.gallery.index(0, 0), 257) || metadataModel.targetOf(metadataModel.allPaths()[0])");
    step("looks at a photo");
    js("shell.currentTarget = metadataModel.targetOf(metadataModel.allPaths()[0])");
    js("shell.go('viewer')");
    spin(1500);
    for (const QString &one : shown()) if (one.contains("could not", Qt::CaseInsensitive)) fault("viewer: " + one);
    picture("viewer");
    step("combines photos");
    js("stackingService.integrate(metadataModel.pathsForTarget(shell.currentTarget).slice(0, 5), '', shell.currentTarget, true, 'sigma', '" + QString(kReal ? "color" : "mono") + "', true, {})");
    until(120000, "!stackingService.stacking");
    same("stackingService.lastError", "");
    if (!QFileInfo::exists(text("stackingService.resultPath"))) fault("no picture came out");
    step("looks again for photos");
    js("shell.go('objects')");
    js("scanner.scanDirectories()");
    until(60000, "!scanner.running");
    same("metadataModel.totalCount", here);
    walk(false);
}

void freeSpace()
{
    const auto now = [] {
        if (!kReal) return freeRoom;
        struct statvfs drive;
        return ::statvfs(scope().toUtf8().constData(), &drive) == 0 ? qint64(drive.f_bavail) * qint64(drive.f_frsize) : qint64(-1);
    };
    const auto compare = [&] {
        until(8000, QString("seestarService.freeBytes === %1").arg(now()));
        const QString words = QString::number(now() / 1e9, 'f', 1) + " GB free";
        say("FREE drive " + QString::number(now()) + ", program " + text("seestarService.freeBytes") + ", on screen " + words);
        ready("telescope");
        sees(words + " on the telescope");
        js("shell.go('folders')");
        sees("Connected, " + words);
    };
    until(8000, "seestarService.hasMyWorks");
    compare();
    if (!kReal) {
        step("the telescope fills up");
        freeRoom -= 1500000000;
        compare();
    }
    plug(false);
    unseen("GB free");
    if (!kReal) freeRoom -= 2000000000;
    plug(true);
    compare();
}

void lastTimeWithBefore()
{
    until(8000, "seestarService.hasMyWorks");
    js("shell.addSeestarFolder()");
    js("scanner.scanDirectories()");
    until(120000, "!scanner.running && metadataModel.totalCount > 0");
}

void lastTimeWithAfter()
{
    check("!seestarService.connected");
    sees("Carry on where you left off?");
    press("Resume");
    until(20000, "!scanner.running");
    spin(500);
    calm();
    picture("resumed");
    same("scanner.directories.length", 0);
    same("metadataModel.totalCount", 0);
    js("shell.go('objects')");
    sees("Your photos will appear here");
    sees("Have a Seestar? Connect it to this computer");
    step("without: looks for new photos");
    js("shell.go('objects')");
    js("scanner.scanDirectories()");
    until(60000, "!scanner.running");
    spin(300);
    picture("looked");
    walk(false);
    plug(true);
    js("scanner.scanDirectories()");
    until(120000, "!scanner.running");
    js("shell.go('objects')");
    spin(300);
    calm();
    if (js("scanner.directories.length").toInt() > 0) same("metadataModel.totalCount", kReal ? text("metadataModel.totalCount") : QString::number(photosThere()));
    copySome(20);
    js("photoIntake.cancel()");
    until(20000, "!photoIntake.working && !scanner.running");
    same("scanner.directories.join()", home("photos/MyWorks"));
}

struct Visit { void (*go)(); bool with; int many; };
const QHash<QString, Visit> visits {
    { "startWithout", { startWithout, false, 0 } }, { "startWith", { startWith, true, 0 } }, { "sortHereWithout", { sortHereWithout, false, 0 } },
    { "arrivesOnReady", { arrivesOnReady, false, 0 } }, { "choiceStaysWhileItSaves", { choiceStaysWhileItSaves, true, 0 } },
    { "arrivesElsewhere", { arrivesElsewhere, false, 0 } }, { "arrivesDuringAQuestion", { arrivesDuringAQuestion, false, 0 } },
    { "leavesDuringAQuestion", { leavesDuringAQuestion, true, 0 } }, { "leavesUnnoticedBeforeYes", { leavesUnnoticedBeforeYes, true, 0 } }, { "arrivesWhileSorting", { arrivesWhileSorting, false, 0 } },
    { "leavesIdle", { leavesIdle, true, 0 } }, { "leavesWhileCounting", { leavesWhileCounting, true, 600 } },
    { "leavesWhileCopying", { leavesWhileCopying, true, 700 } }, { "leavesWhileReading", { leavesWhileReading, true, 900 } },
    { "leavesWhileCopyingByItself", { leavesWhileCopyingByItself, true, 700 } }, { "arrivesWithBothOn", { arrivesWithBothOn, false, 300 } }, { "comesBackAfterTheWelcome", { comesBackAfterTheWelcome, true, 0 } }, { "copiesStayUsable", { copiesStayUsable, true, 0 } },
    { "freeSpace", { freeSpace, true, 0 } }, { "offersTheTrash", { offersTheTrash, true, 0 } },
    { "leavesDuringTheOffer", { leavesDuringTheOffer, true, 0 } }, { "leavesUnnoticedDuringTheOffer", { leavesUnnoticedDuringTheOffer, true, 0 } },
    { "copiesJpegsByItself", { copiesJpegsByItself, true, 0 } }, { "choosesNoJpegs", { choosesNoJpegs, true, 0 } }, { "stillNoJpegs", { stillNoJpegs, true, 0 } },
    { "lastTimeWithBefore", { lastTimeWithBefore, true, 0 } }, { "lastTimeWithAfter", { lastTimeWithAfter, false, 0 } },
};

void visit()
{
    const QString name = qEnvironmentVariable("MERIDIAN_VISIT");
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 9));
    QTimer::singleShot(600, qApp, [name] {
        lastStep = "start";
        const bool strange = js("seestarService.connected").toBool() && text("seestarService.mountPath") != scope();
        if (strange) fault("another telescope is connected, so nothing was tried");
        else {
            if (window()) window()->resize(1180, 860);
            spin(1500);
            longest = 0;
            visits[name].go();
        }
        say(QString("LONGEST FREEZE %1 ms").arg(longest));
        if (longest > 3000) fault(QString("the window froze for %1 ms").arg(longest));
        if (js("shell.working").toBool()) { js("shell.stopEverything()"); until(20000, "!shell.working"); }
        fprintf(stderr, "VISIT DONE %d\n", faults);
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(faults ? 1 : 0); });
    });
}

void begin()
{
    const QString name = qEnvironmentVariable("MERIDIAN_VISIT");
    if (!visits.contains(name)) return;
    qunsetenv("LD_PRELOAD");
    makeTelescope(visits[name].many);
    if (!kReal && visits[name].with != isThere()) {
        QDir().mkpath(QFileInfo(scope()).path());
        QDir().rename(visits[name].with ? home("away") : scope(), visits[name].with ? scope() : home("away"));
    }
    visit();
}

}

Q_COREAPP_STARTUP_FUNCTION(begin)

#ifndef MERIDIAN_REAL_DRIVES
QList<QStorageInfo> QStorageInfo::mountedVolumes() { return {}; }
qint64 QStorageInfo::bytesAvailable() const { return freeRoom; }
#endif
