#include "skyglowservice.h"
#include "fitsparser.h"
#include "fitspixelreader.h"
#include "fitswriter.h"
#include "pathrules.h"
#include "picturemaker.h"
#include "skyglowstore.h"
#include "workers.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointF>
#include <QSettings>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <algorithm>
#include <cmath>

using namespace SkyGlow;

namespace {

constexpr size_t kMostPoints = 2000, kMostAreas = 200;
constexpr int kMostSteps = 100;
constexpr double kSmallest = 0.003, kLargest = 2.0;

const QStringList kModes { "off", "auto", "gentle", "strong" };

bool isJpeg(const QString &path)
{
    return path.endsWith(QLatin1String(".jpg"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".jpeg"), Qt::CaseInsensitive);
}

double inside(double v) { return std::clamp(v, 0.0, 1.0); }

bool untouched(const Settings &s, bool alsoMode)
{
    Settings plain;
    if (!alsoMode) plain.mode = s.mode;
    return s.signature() == plain.signature() && s.amount == plain.amount;
}

void measureOutline(Area &area, double tall)
{
    double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
    for (const QPointF &p : area.outline) {
        left = std::min(left, p.x()); right = std::max(right, p.x());
        top = std::min(top, p.y()); bottom = std::max(bottom, p.y());
    }
    area.x = (left + right) / 2.0;
    area.y = (top + bottom) / 2.0;
    area.r = std::max(right - left, (bottom - top) * tall) / 2.0;
}

QString modeName(Mode mode) { return kModes.at(int(mode)); }

}

SkyGlowService::SkyGlowService(QObject *parent) : QObject(parent)
{
    m_keepSoon.setSingleShot(true);
    m_keepSoon.setInterval(400);
    connect(&m_keepSoon, &QTimer::timeout, this, &SkyGlowService::keepNow);
}

SkyGlowService::~SkyGlowService()
{
    keepNow();
    for (const Job &job : std::as_const(m_jobs)) if (job.state) job.state->storeRelaxed(PictureMaker::Stopped);
    for (Job &job : m_jobs) job.work.waitForFinished();
    PictureMaker::hold({});
}

QString SkyGlowService::textOf(Trouble trouble)
{
    switch (trouble) {
    case Trouble::None: return {};
    case Trouble::NoPhoto: return tr("Open a photo first.");
    case Trouble::Jpeg: return tr("This is a finished JPEG picture. Light pollution can only be removed from FITS photos.");
    case Trouble::Unreadable: return tr("This photo could not be read.");
    case Trouble::TooLarge: return tr("This photo is too large to open with the memory that is free. Close other programs and try again.");
    case Trouble::TooSmall: return tr("This picture is too small to find the light pollution in it.");
    case Trouble::OnTelescope: return tr("Nothing can be saved on the telescope. Choose a folder on this computer.");
    case Trouble::OriginalGone: return tr("The photo could not be read again. Check that its drive is connected.");
    case Trouble::OtherKind: return tr("This kind of file cannot be saved with its light pollution removed.");
    case Trouble::CannotWrite: return tr("The file could not be saved. Choose another folder, or check that this one can be written to and has enough free space.");
    case Trouble::GlowNotWritten: return tr("The photo was saved, but the file with the removed glow could not be saved. Check that there is enough free space.");
    case Trouble::NothingFound: return tr("Nothing was saved, because no light pollution could be worked out for this photo.");
    case Trouble::Stopped: return tr("Stopped. No file was saved.");
    }
    return {};
}

QString SkyGlowService::stampOf(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() ? QString::number(info.size()) + '|' + QString::number(info.lastModified().toMSecsSinceEpoch()) : QString();
}

SkyGlow::Mode SkyGlowService::modeNow() const
{
    return m_settings.mode == Mode::Off && m_finishing && !m_modeChosen ? Mode::Automatic : m_settings.mode;
}

Settings SkyGlowService::settingsNow() const
{
    Settings now = m_settings;
    now.mode = modeNow();
    return now;
}

QString SkyGlowService::mode() const { return modeName(modeNow()); }

QString SkyGlowService::chosen() const
{
    return m_found.glow && modeNow() == Mode::Automatic ? modeName(m_found.glow->chosen) : QString();
}

QString SkyGlowService::reason() const
{
    if (!m_found.glow || modeNow() != Mode::Automatic) return {};
    switch (m_found.glow->reason) {
    case Reason::None: return {};
    case Reason::NoPlace: return tr("The photo does not say where in the sky it was taken, so Meridian chose Gentle to be safe.");
    case Reason::BigGalaxy: return tr("A galaxy fills most of the picture, so Meridian chose Gentle, which keeps its faint light.");
    case Reason::Nebula: return tr("There seems to be nebula all over the picture, so Meridian chose Gentle, which keeps it.");
    case Reason::LittleSky: return tr("There is too little empty sky in the picture for Strong, so Meridian chose Gentle.");
    case Reason::EnoughSky: return tr("There is enough empty sky in the picture, so Meridian chose Strong.");
    }
    return {};
}

QString SkyGlowService::warning() const
{
    if (!m_found.glow || modeNow() == Mode::Off) return {};
    switch (m_found.glow->warning) {
    case Warning::None: return {};
    case Warning::SharpEdges: return tr("The brightness of this picture changes in sharp steps, for example where photos were joined. Those steps cannot be removed here.");
    case Warning::TakesObject: return tr("Strong may also take away faint light of the galaxy or nebula in this picture. Compare it with Gentle.");
    case Warning::TooFewPoints: return tr("There are too few sky points to work out the light pollution. Add points, or make the protected areas smaller.");
    }
    return {};
}

QString SkyGlowService::look() const
{
    return available() && modeNow() != Mode::Off ? QStringLiteral("gl=%1&gk=%2").arg(int(modeNow())).arg(m_key) : QString();
}

QVariantMap SkyGlowService::settings() const
{
    const bool strong = modeNow() == Mode::Strong || (modeNow() == Mode::Automatic && m_found.glow && m_found.glow->chosen == Mode::Strong);
    return { { "count", m_settings.count }, { "tolerance", m_settings.tolerance }, { "smoothness", m_settings.smoothness }, { "amount", m_settings.amount },
             { "shape", strong ? QStringLiteral("flexible") : m_settings.straight ? QStringLiteral("straight") : QStringLiteral("curve") },
             { "divide", m_settings.divide }, { "sameShape", m_settings.sameShape } };
}

bool SkyGlowService::changedByHand() const { return !untouched(m_settings, false); }

void SkyGlowService::setPath(const QString &path)
{
    if (path == m_path) return;
    keepNow();
    if (m_state) m_state->storeRelaxed(PictureMaker::Stopped);
    m_state.reset();
    m_path = path;
    m_finishing = m_modeChosen = false;
    m_found = {};
    m_shown.reset();
    m_foundFor.clear();
    m_tall = 1.0;
    m_before.clear();
    m_after.clear();
    m_trouble = path.isEmpty() ? Trouble::NoPhoto : isJpeg(path) ? Trouble::Jpeg : Trouble::None;
    m_settings = available() ? SkyGlowStore::settings(path).value_or(Settings()) : Settings();
    PictureMaker::hold(available() ? path : QString());
    if (!saving()) {
        m_savedPath.clear();
        m_savedGlowPath.clear();
        m_error = Trouble::None;
        m_needsFolder = false;
    }
    update(false);
}

void SkyGlowService::setMode(const QString &mode)
{
    const int wanted = int(kModes.indexOf(mode));
    if (wanted < 0 || m_path.isEmpty()) return;
    const bool same = Mode(wanted) == modeNow();
    if (same && Mode(wanted) == m_settings.mode) return;
    m_modeChosen = true;
    m_settings.mode = Mode(wanted);
    if (!same) m_settings.straight = false;
    update();
}

void SkyGlowService::set(const QString &key, const QVariant &value)
{
    if (m_path.isEmpty()) return;
    const Settings before = m_settings;
    if (key == QLatin1String("shape")) {
        const QString shape = value.toString();
        if (!QStringList { "straight", "curve", "flexible" }.contains(shape)) return;
        if (shape == settings().value("shape").toString() && editable()) return;
        m_modeChosen = true;
        m_settings.mode = shape == QLatin1String("flexible") ? Mode::Strong : Mode::Gentle;
        m_settings.straight = shape == QLatin1String("straight");
        update();
        return;
    }
    if (key == QLatin1String("divide")) m_settings.divide = value.toBool();
    else if (key == QLatin1String("sameShape")) m_settings.sameShape = value.toBool();
    else {
        bool fine = false;
        const double v = value.toDouble(&fine);
        double *const slider = key == QLatin1String("count") ? &m_settings.count : key == QLatin1String("tolerance") ? &m_settings.tolerance
                             : key == QLatin1String("smoothness") ? &m_settings.smoothness : key == QLatin1String("amount") ? &m_settings.amount : nullptr;
        if (!slider || !fine || !std::isfinite(v)) return;
        *slider = inside(v);
    }
    if (before.signature() != m_settings.signature() || before.amount != m_settings.amount) update();
}

SkyGlowService::Edits SkyGlowService::edits() const { return { m_settings.points, m_settings.removedPoints, m_settings.areas, m_settings.removedAreas }; }

void SkyGlowService::apply(const Edits &edits)
{
    m_settings.points = edits.points;
    m_settings.removedPoints = edits.removedPoints;
    m_settings.areas = edits.areas;
    m_settings.removedAreas = edits.removedAreas;
    update();
}

void SkyGlowService::rememberEdits()
{
    m_before.append(edits());
    if (m_before.size() > kMostSteps) m_before.removeFirst();
    m_after.clear();
}

int SkyGlowService::newId() const
{
    int lowest = 0;
    for (const Point &p : m_settings.points) lowest = std::min(lowest, p.id);
    for (const Area &a : m_settings.areas) lowest = std::min(lowest, a.id);
    return lowest - 1;
}

void SkyGlowService::addPoint(double x, double y)
{
    if (!editable() || !std::isfinite(x + y) || m_settings.points.size() >= kMostPoints) return;
    rememberEdits();
    m_settings.points.push_back({ newId(), inside(x), inside(y) });
    update();
}

void SkyGlowService::movePoint(int id, double x, double y)
{
    if (!editable() || !std::isfinite(x + y)) return;
    const Point moved { id, inside(x), inside(y) };
    const auto own = std::find_if(m_settings.points.begin(), m_settings.points.end(), [&](const Point &p) { return p.id == id; });
    if (own != m_settings.points.end()) {
        if (own->x == moved.x && own->y == moved.y) return;
        const auto at = own - m_settings.points.begin();
        rememberEdits();
        m_settings.points[size_t(at)] = moved;
    } else {
        const bool known = m_found.glow && std::any_of(m_found.glow->points.begin(), m_found.glow->points.end(), [&](const Spot &p) { return p.place.id == id; });
        const auto &gone = m_settings.removedPoints;
        if (!known || std::find(gone.begin(), gone.end(), id) != gone.end() || m_settings.points.size() >= kMostPoints) return;
        rememberEdits();
        m_settings.removedPoints.push_back(id);
        m_settings.points.push_back(moved);
    }
    update();
}

void SkyGlowService::removePoint(int id)
{
    if (!editable()) return;
    const auto own = std::find_if(m_settings.points.begin(), m_settings.points.end(), [&](const Point &p) { return p.id == id; });
    if (own != m_settings.points.end()) {
        const auto at = own - m_settings.points.begin();
        rememberEdits();
        m_settings.points.erase(m_settings.points.begin() + at);
    } else {
        const bool known = m_found.glow && std::any_of(m_found.glow->points.begin(), m_found.glow->points.end(), [&](const Spot &p) { return p.place.id == id; });
        const auto &gone = m_settings.removedPoints;
        if (!known || std::find(gone.begin(), gone.end(), id) != gone.end()) return;
        rememberEdits();
        m_settings.removedPoints.push_back(id);
    }
    update();
}

void SkyGlowService::placeAgain()
{
    if (!editable() || !m_settings.pointsByHand()) return;
    rememberEdits();
    m_settings.points.clear();
    m_settings.removedPoints.clear();
    update();
}

void SkyGlowService::addCircle(double x, double y, double r)
{
    if (!editable() || !std::isfinite(x + y + r) || r <= 0.0 || m_settings.areas.size() >= kMostAreas) return;
    rememberEdits();
    m_settings.areas.push_back({ newId(), inside(x), inside(y), std::clamp(r, kSmallest, kLargest), {}, {} });
    update();
}

void SkyGlowService::addOutline(const QVariantList &points)
{
    if (!editable() || points.size() < 3 || m_settings.areas.size() >= kMostAreas) return;
    Area area;
    area.id = newId();
    const qsizetype each = (points.size() - 1) / 400 + 1;
    for (qsizetype k = 0; k < points.size(); k += each) {
        const QVariantMap map = points.at(k).toMap();
        const QPointF p = map.isEmpty() ? points.at(k).toPointF() : QPointF(map.value("x").toDouble(), map.value("y").toDouble());
        if (!std::isfinite(p.x() + p.y())) return;
        area.outline.push_back({ inside(p.x()), inside(p.y()) });
    }
    if (area.outline.size() < 3) return;
    measureOutline(area, m_tall);
    if (area.r < kSmallest) return;
    rememberEdits();
    m_settings.areas.push_back(area);
    update();
}

Area *SkyGlowService::ownArea(int id)
{
    const auto find = [&] { return std::find_if(m_settings.areas.begin(), m_settings.areas.end(), [&](const Area &a) { return a.id == id; }); };
    if (const auto own = find(); own != m_settings.areas.end()) {
        const auto at = own - m_settings.areas.begin();
        rememberEdits();
        return &m_settings.areas[size_t(at)];
    }
    if (!m_found.glow || m_settings.areas.size() >= kMostAreas) return nullptr;
    for (const Zone &zone : m_found.glow->areas) {
        if (zone.own || zone.place.id != id || m_settings.removedAreas.contains(zone.place.name)) continue;
        rememberEdits();
        m_settings.removedAreas << zone.place.name;
        m_settings.areas.push_back(zone.place);
        return &m_settings.areas.back();
    }
    return nullptr;
}

void SkyGlowService::moveArea(int id, double dx, double dy)
{
    if (!editable() || !std::isfinite(dx + dy) || (dx == 0.0 && dy == 0.0)) return;
    Area *const area = ownArea(id);
    if (!area) return;
    const double x = inside(area->x + dx), y = inside(area->y + dy);
    for (QPointF &p : area->outline) p += QPointF(x - area->x, y - area->y);
    area->x = x;
    area->y = y;
    update();
}

void SkyGlowService::resizeArea(int id, double r)
{
    if (!editable() || !std::isfinite(r) || r <= 0.0) return;
    Area *const area = ownArea(id);
    if (!area) return;
    const double wanted = std::clamp(r, kSmallest, kLargest), by = area->r > 0.0 ? wanted / area->r : 1.0;
    const QPointF middle(area->x, area->y);
    for (QPointF &p : area->outline) p = middle + (p - middle) * by;
    area->r = wanted;
    update();
}

void SkyGlowService::removeArea(int id)
{
    if (!editable()) return;
    const auto own = std::find_if(m_settings.areas.begin(), m_settings.areas.end(), [&](const Area &a) { return a.id == id; });
    if (own != m_settings.areas.end()) {
        const auto at = own - m_settings.areas.begin();
        rememberEdits();
        m_settings.areas.erase(m_settings.areas.begin() + at);
        update();
        return;
    }
    if (!m_found.glow) return;
    for (const Zone &zone : m_found.glow->areas) {
        if (zone.own || zone.place.id != id || m_settings.removedAreas.contains(zone.place.name)) continue;
        rememberEdits();
        m_settings.removedAreas << zone.place.name;
        update();
        return;
    }
}

void SkyGlowService::undo()
{
    if (m_before.isEmpty()) return;
    m_after.append(edits());
    apply(m_before.takeLast());
}

void SkyGlowService::redo()
{
    if (m_after.isEmpty()) return;
    m_before.append(edits());
    apply(m_after.takeLast());
}

void SkyGlowService::copySettings()
{
    if (m_path.isEmpty()) return;
    Settings copy = settingsNow();
    copy.points.clear();
    copy.removedPoints.clear();
    copy.areas.clear();
    copy.removedAreas.clear();
    m_copied = copy;
    emit changed();
}

void SkyGlowService::useCopied()
{
    if (!m_copied || m_path.isEmpty()) return;
    const Edits mine = edits();
    m_settings = *m_copied;
    m_modeChosen = true;
    apply(mine);
}

void SkyGlowService::reset()
{
    if (m_path.isEmpty()) return;
    m_settings = {};
    m_modeChosen = false;
    if (!m_finishing) m_settings.mode = Mode::Automatic;
    m_before.clear();
    m_after.clear();
    update();
}

void SkyGlowService::useAutomaticForFinish(bool on)
{
    if (m_finishing == on) return;
    const Mode before = modeNow();
    m_finishing = on;
    m_modeChosen = false;
    if (modeNow() != before) update(false);
}

SkyGlowService::Found SkyGlowService::findOut(const QString &path, const Settings &settings, const QAtomicInt *state)
{
    Found found;
    found.stamp = stampOf(path);
    const auto useSize = [&](int width, int height) {
        const int size = std::max(12, std::max(width, height) / 48);
        found.tall = width > 0 ? double(height) / width : 1.0;
        if (width / size < 4 || height / size < 4) found.trouble = Trouble::TooSmall;
    };
    if (settings.mode == Mode::Off) {
        const QHash<QString, QVariant> header = FitsParser::parseHeader(path);
        const int width = header.value("NAXIS1").toInt(), height = header.value("NAXIS2").toInt();
        if (width < 1 || height < 1) found.trouble = Trouble::Unreadable;
        else useSize(width, height);
        return found;
    }
    if (!PictureMaker::isHeld(path))
        if (const auto kept = SkyGlowStore::find(path)) {
            found.cells = kept->cells;
            found.glow = kept->glow && kept->signature == settings.signature() ? kept->glow : SkyGlow::fit(*kept->cells, settings, state);
        }
    if (!found.cells) {
        const PictureMaker::Sky sky = PictureMaker::skyIn(path, settings, state);
        found.cells = sky.cells;
        found.glow = sky.glow;
    }
    if (found.cells) useSize(found.cells->width, found.cells->height);
    else found.trouble = FitsPixelReader::tooBig(path) ? Trouble::TooLarge : Trouble::Unreadable;
    return found;
}

void SkyGlowService::track(const State &state, const QFuture<void> &work)
{
    m_jobs.removeIf([](const Job &job) { return job.work.isFinished(); });
    m_jobs << Job { state, work };
}

void SkyGlowService::update(bool keep)
{
    static int lastKey = 0;
    if (m_state) m_state->storeRelaxed(PictureMaker::Stopped);
    m_state.reset();
    if (keep) {
        m_unkept = true;
        m_keepSoon.start();
    }
    if (m_path.isEmpty() || isJpeg(m_path)) {
        showLists();
        emit changed();
        return;
    }
    const Settings now = settingsNow();
    m_key = ++lastKey;
    PictureMaker::remember(m_key, m_path, now);
    const QByteArray wanted = now.signature();
    if (m_found.glow && m_foundFor.left(4) != wanted.left(4)) m_found.glow.reset();
    if (!m_found.glow || m_foundFor != wanted) {
        m_state = std::make_shared<QAtomicInt>(PictureMaker::Running);
        auto *watcher = new QFutureWatcher<Found>(this);
        connect(watcher, &QFutureWatcher<Found>::finished, this, [this, watcher, wanted, state = m_state] {
            watcher->deleteLater();
            if (m_state != state) return;
            m_state.reset();
            m_found = watcher->result();
            m_foundFor = wanted;
            m_trouble = m_found.trouble;
            if (m_found.tall > 0.0) m_tall = m_found.tall;
            if (m_found.glow) m_keepSoon.start();
            showLists();
            emit changed();
        });
        const auto job = QtConcurrent::run(&Workers::jobs(), [path = m_path, now, state = m_state] { return findOut(path, now, state.get()); });
        track(m_state, QFuture<void>(job));
        watcher->setFuture(job);
    }
    showLists();
    emit changed();
}

void SkyGlowService::showLists()
{
    m_points.clear();
    m_areas.clear();
    if (m_found.glow || !m_state) m_shown = m_found.glow;
    if (!editable()) return;
    const auto point = [&](const Point &p, bool used, bool own) {
        m_points.append(QVariantMap { { "id", p.id }, { "x", p.x }, { "y", p.y }, { "used", used }, { "own", own } });
    };
    const auto area = [&](const Area &a, bool own) {
        QVariantList outline;
        for (const QPointF &p : a.outline) outline.append(QVariantMap { { "x", p.x() }, { "y", p.y() } });
        m_areas.append(QVariantMap { { "id", a.id }, { "kind", outline.isEmpty() ? QStringLiteral("circle") : QStringLiteral("free") },
                                     { "x", a.x }, { "y", a.y }, { "r", a.r }, { "outline", outline }, { "own", own } });
    };
    if (m_shown) {
        const auto &gone = m_settings.removedPoints;
        for (const Spot &p : m_shown->points)
            if (!p.own && std::find(gone.begin(), gone.end(), p.place.id) == gone.end()) point(p.place, p.used, false);
        for (const Zone &z : m_shown->areas)
            if (!z.own && !m_settings.removedAreas.contains(z.place.name)) area(z.place, false);
    }
    const bool settled = m_found.glow && !m_state;
    for (const Point &p : m_settings.points) {
        const bool used = !settled || std::any_of(m_found.glow->points.begin(), m_found.glow->points.end(), [&](const Spot &s) { return s.own && s.used && s.place.id == p.id; });
        point(p, used, true);
    }
    for (const Area &a : m_settings.areas) area(a, true);
}

void SkyGlowService::keepNow()
{
    m_keepSoon.stop();
    if (m_path.isEmpty() || isJpeg(m_path)) { m_unkept = false; return; }
    if (m_unkept && QFileInfo::exists(m_path)) {
        if (untouched(m_settings, true)) SkyGlowStore::dropSettings(m_path);
        else SkyGlowStore::keepSettings(m_path, m_settings);
    }
    m_unkept = false;
    if (!m_found.glow || m_state || m_found.stamp.isEmpty()) return;
    track({}, QtConcurrent::run(&Workers::jobs(), [path = m_path, found = m_found, signature = m_foundFor] {
        const auto before = SkyGlowStore::find(path);
        if (!(before && before->glow && before->signature == signature) && stampOf(path) == found.stamp)
            SkyGlowStore::keep(path, { found.cells, signature, found.glow });
    }));
}

SkyGlowService::Saved SkyGlowService::write(const QString &path, const Settings &settings, bool alsoGlow, const QString &folder, const QString &telescope, const QAtomicInt *state)
{
    const auto stopped = [state] { return state->loadRelaxed() == PictureMaker::Stopped; };
    const PictureMaker::Sky sky = PictureMaker::skyIn(path, settings, state);
    if (stopped()) return { Trouble::Stopped, {}, {} };
    if (!sky.glow) return { Trouble::OriginalGone, {}, {} };
    if (sky.glow->warning == Warning::TooFewPoints) return { Trouble::NothingFound, {}, {} };
    const QString way = QStringLiteral("%1%2").arg(sky.glow->chosen == Mode::Strong ? "Strong" : "Gentle", settings.mode == Mode::Automatic ? " (chosen automatically)" : "");
    const QString maker = QStringLiteral("Meridian ") + QCoreApplication::applicationVersion();
    Saved saved;
    for (const bool glow : { false, true }) {
        if (glow && !alsoGlow) break;
        const PictureMaker::Flat flat = PictureMaker::flat(path, settings, glow, state);
        FitsWriter::Result result;
        if (stopped()) result.outcome = FitsWriter::Outcome::Stopped;
        else if (!flat.width) result.outcome = FitsWriter::Outcome::UnreadableOriginal;
        else {
            FitsWriter::Picture picture { flat.width, flat.height, {} };
            for (int c = 0; c < flat.channels; ++c) picture.planes.push_back(&flat.plane[c]);
            const QString history = glow ? QStringLiteral("%1: the light pollution found in this photo, %2").arg(maker, way)
                                         : QStringLiteral("%1: light pollution removed, %2, amount %3 percent%4").arg(maker, way).arg(qRound(settings.amount * 100)).arg(settings.divide ? ", divided" : "");
            result = FitsWriter::saveBeside(path, picture, history, glow ? FitsWriter::Kind::Glow : FitsWriter::Kind::NoGlow, telescope, folder, stopped);
        }
        if (result.outcome == FitsWriter::Outcome::Saved) {
            (glow ? saved.glowPath : saved.path) = result.path;
            continue;
        }
        if (result.outcome == FitsWriter::Outcome::Stopped) {
            if (!saved.path.isEmpty()) PathRules::patiently([&] { return QFile::remove(saved.path) || !QFileInfo::exists(saved.path); });
            return { Trouble::Stopped, {}, {} };
        }
        saved.trouble = glow ? Trouble::GlowNotWritten
                      : result.outcome == FitsWriter::Outcome::OnTelescope ? Trouble::OnTelescope
                      : result.outcome == FitsWriter::Outcome::UnreadableOriginal ? Trouble::OriginalGone
                      : result.outcome == FitsWriter::Outcome::WrongSize ? Trouble::OtherKind : Trouble::CannotWrite;
        break;
    }
    return saved;
}

void SkyGlowService::save(bool alsoGlow, const QString &folder)
{
    if (saving() || !editable()) return;
    m_savedPath.clear();
    m_savedGlowPath.clear();
    m_error = Trouble::None;
    m_needsFolder = false;
    m_saving = std::make_shared<QAtomicInt>(PictureMaker::Running);
    auto *watcher = new QFutureWatcher<Saved>(this);
    connect(watcher, &QFutureWatcher<Saved>::finished, this, [this, watcher] {
        watcher->deleteLater();
        const Saved saved = watcher->result();
        m_saving.reset();
        m_savedPath = saved.path;
        m_savedGlowPath = saved.glowPath;
        m_error = saved.trouble;
        m_needsFolder = saved.trouble == Trouble::OnTelescope || saved.trouble == Trouble::CannotWrite;
        emit changed();
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [path = m_path, now = settingsNow(), alsoGlow, folder, telescope = m_telescope, state = m_saving] {
        return write(path, now, alsoGlow, folder, telescope, state.get());
    });
    track(m_saving, QFuture<void>(job));
    watcher->setFuture(job);
    emit changed();
}

void SkyGlowService::cancelSave()
{
    if (m_saving) m_saving->storeRelaxed(PictureMaker::Stopped);
}

void SkyGlowService::clearSaved()
{
    if (saving()) return;
    m_savedPath.clear();
    m_savedGlowPath.clear();
    m_error = Trouble::None;
    m_needsFolder = false;
    emit changed();
}

QString SkyGlowService::chooseFolder()
{
    QString folder = QSettings().value("skyglow/folder").toString();
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString picked = QFileDialog::getExistingDirectory(nullptr, tr("Choose where to save the photo"), folder);
    if (!picked.isEmpty()) QSettings().setValue("skyglow/folder", picked);
    return picked;
}
