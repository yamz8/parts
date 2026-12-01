#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace {

bool kindFits(const QString &slot, const QString &kind, const QString &offerKind) {
    if (slot == "add-gpu")
        return offerKind == "egpu" || offerKind == "gpu";
    if (slot == "add-drive" || slot.startsWith("drive"))
        return offerKind == "drive";
    if (slot == "gpu" || slot.startsWith("gpu"))
        return offerKind == "gpu";
    return offerKind == kind;
}

} // namespace

Backend::Backend(const QString &root, const QString &planPath, QObject *parent) : QObject(parent), m_planPath(planPath) {
    QString scanRoot = root;
    if (scanRoot.isEmpty())
        scanRoot = qEnvironmentVariable("PARTS_ROOT");
    if (scanRoot.isEmpty())
        scanRoot = "/";
    m_machine = scanMachine(scanRoot);
    rememberSaved();
    if (!planPath.isEmpty() && QFileInfo::exists(planPath)) {
        QFile file(planPath);
        if (file.open(QIODevice::ReadOnly))
            applyDocument(QJsonDocument::fromJson(file.readAll()).object(), true);
    }
    const auto rows = slotList();
    m_selectedIndex = 0;
    for (int i = 0; i < rows.size(); ++i) {
        if (rows.at(i).toMap().value("slot").toString() == "memory") {
            m_selectedIndex = i;
            break;
        }
    }
}

QString Backend::defaultPlanPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/parts/plan.json";
}

QString Backend::machineName() const {
    const QString title = machineTitle(m_machine);
    return title.isEmpty() ? tr("This computer") : title;
}

QString Backend::chassis() const {
    return m_machine.chassis;
}

QString Backend::plannedChassis() const {
    const QString chassis = ::plannedChassis(m_machine, m_plan);
    return chassis.isEmpty() ? m_machine.chassis : chassis;
}

QString Backend::notice() const {
    QStringList lines;
    for (const QString &code : m_machine.noticeCodes) {
        if (code == "memory-modules-unread")
            lines << tr("Individual memory modules could not be read. The firmware table is not readable from this "
                        "account, so memory is shown as one total.");
        else if (code == "memory-type-inferred")
            lines << tr("Memory type was inferred from the processor, not read from a module.");
    }
    if (m_extraNotice == "plan-other-machine")
        lines << tr("A saved plan for another computer was left unused.");
    return lines.join("\n");
}

QString Backend::displayName(const Part &part) const {
    if (!part.translateName || part.name.isEmpty())
        return part.name;
    if (part.name == "Installed memory")
        return tr("Installed memory");
    if (part.name == "Processor")
        return tr("Processor");
    if (part.name == "Graphics")
        return tr("Graphics");
    if (part.name == "Board")
        return tr("Board");
    if (part.name == "NVMe drive")
        return tr("NVMe drive");
    if (part.name == "SATA drive")
        return tr("SATA drive");
    if (part.name == "Thunderbolt eGPU enclosure")
        return tr("Thunderbolt eGPU enclosure");
    if (part.name == "ATX motherboard, LGA1700, DDR5")
        return tr("ATX motherboard, LGA1700, DDR5");
    if (part.name == "microATX motherboard, AM5, DDR5")
        return tr("microATX motherboard, AM5, DDR5");
    if (part.name == "Notebook board, soldered processor, DDR4 SODIMM")
        return tr("Notebook board, soldered processor, DDR4 SODIMM");
    return part.name;
}

QString Backend::slotLabel(const QString &slot, const QString &kind) const {
    if (slot == "add-drive")
        return tr("Add storage");
    if (slot == "add-gpu")
        return tr("Add graphics");
    if (kind == "cpu")
        return tr("Processor");
    if (kind == "memory")
        return tr("Memory");
    if (kind == "gpu")
        return tr("Graphics");
    if (kind == "egpu")
        return tr("External graphics");
    if (kind == "drive")
        return tr("Storage");
    if (kind == "board")
        return tr("Board");
    return kind;
}

QString Backend::formatBytes(qint64 bytes) const {
    if (bytes > 0 && bytes % (1000LL * 1000 * 1000 * 1000) == 0)
        return tr("%1 TB").arg(QLocale().toString(bytes / (1000LL * 1000 * 1000 * 1000)));
    if (bytes > 0 && bytes % (1024LL * 1024 * 1024) == 0)
        return tr("%1 GB").arg(QLocale().toString(bytes / (1024LL * 1024 * 1024)));
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeIecFormat);
}

QString Backend::summary(const Part &part) const {
    QStringList bits;
    if (!part.socket.isEmpty())
        bits << part.socket;
    if (part.soldered)
        bits << tr("Soldered");
    if (!part.memoryType.isEmpty())
        bits << part.memoryType;
    if (part.formFactor == "M.2" || part.formFactor == "SODIMM" || part.formFactor == "DIMM" || part.formFactor == "2.5-inch"
        || part.formFactor == "ATX" || part.formFactor == "mATX")
        bits << part.formFactor;
    if (!part.interface.isEmpty() && part.interface != "integrated")
        bits << part.interface;
    if (part.capacityBytes > 0)
        bits << formatBytes(part.capacityBytes);
    if (part.tdpWatts > 0)
        bits << tr("%1 W").arg(part.tdpWatts);
    return bits.join(" · ");
}

QString Backend::findingText(const Finding &finding) const {
    const QString a = finding.args.value(0);
    const QString b = finding.args.value(1);
    if (finding.code == "cpu-soldered")
        return tr("This processor is soldered to the board, so it cannot be swapped.");
    if (finding.code == "socket-mismatch")
        return tr("This processor needs a %1 socket. The board has %2.").arg(a, b);
    if (finding.code == "socket-unknown")
        return tr("The socket was not identified, so this processor swap is not confirmed.");
    if (finding.code == "memory-type")
        return tr("This memory is %1. This machine takes %2.").arg(a, b);
    if (finding.code == "memory-form")
        return tr("This memory is %1. This machine takes %2.").arg(a, b);
    if (finding.code == "memory-over-max")
        return tr("This plan has %1 of memory. This model is specified for up to %2.")
            .arg(formatBytes(a.toLongLong()), formatBytes(b.toLongLong()));
    if (finding.code == "memory-slots")
        return tr("This kit uses %1 slots. This model has %2.").arg(a, b);
    if (finding.code == "memory-per-slot")
        return tr("This module is %1. This model lists at most %2 per slot.")
            .arg(formatBytes(a.toLongLong()), formatBytes(b.toLongLong()));
    if (finding.code == "memory-unconfirmed")
        return tr("Individual memory modules could not be read, so which slots are free is not known.");
    if (finding.code == "memory-type-unknown")
        return tr("Memory type was not read from this machine, so this swap is not confirmed.");
    if (finding.code == "gpu-fixed")
        return tr("The graphics in this machine are not a replaceable card.");
    if (finding.code == "gpu-desktop-in-laptop")
        return tr("A desktop graphics card does not fit this notebook.");
    if (finding.code == "egpu-no-tb")
        return tr("No Thunderbolt controller was found, so an external GPU has nowhere to connect.");
    if (finding.code == "egpu-external")
        return tr("An external GPU connects over Thunderbolt and does not replace the internal graphics.");
    if (finding.code == "drive-form")
        return tr("This drive is %1. The bay that was found takes %2.").arg(a, b);
    if (finding.code == "drive-form-unknown")
        return tr("This drive is %1. Whether the bay takes that shape was not confirmed.").arg(a);
    if (finding.code == "drive-interface")
        return tr("This drive is %1. The bay that was found is %2.").arg(a, b);
    if (finding.code == "drive-bay")
        return tr("A free drive bay was not confirmed. Only the drives that were found are known to fit.");
    if (finding.code == "drive-bay-full")
        return tr("Every drive bay this model lists is already full.");
    if (finding.code == "drive-over-spec")
        return tr("This model's specification lists storage up to %1. A larger drive may still fit the bay, but it "
                  "is not a listed option.")
            .arg(formatBytes(b.toLongLong()));
    if (finding.code == "board-form")
        return tr("This board is %1. It does not fit this notebook.").arg(a);
    if (finding.code == "clearance")
        return tr("Case clearance was not measured, so this card may not fit.");
    if (finding.code == "power-unknown")
        return tr("Power supply wattage was not read, so this %1 W part is not confirmed.").arg(a);
    return {};
}

QList<Finding> Backend::findingsFor(const Plan &plan) const {
    QList<Finding> found = checkPlan(m_machine, plan);
    std::stable_sort(found.begin(), found.end(), [](const Finding &left, const Finding &right) {
        return left.severity == "block" && right.severity != "block";
    });
    return found;
}

QList<Finding> Backend::findings() const {
    return findingsFor(m_plan);
}

QVariantMap partMap(const Part &part, const QString &name, bool changed, bool blocked) {
    return {{"slot", part.slot}, {"kind", part.kind}, {"name", name}, {"changed", changed}, {"blocked", blocked}};
}

QVariantList Backend::installed() const {
    QVariantList list;
    for (const Part &part : m_machine.parts)
        list << partMap(part, displayName(part), false, false);
    return list;
}

QVariantList Backend::planned() const {
    const auto found = findings();
    QVariantList list;
    for (const Part &part : plannedParts(m_machine, m_plan)) {
        bool changed = part.source == "catalog";
        bool blocked = false;
        for (const Finding &finding : found)
            if (finding.slot == part.slot && finding.severity == "block")
                blocked = true;
        list << partMap(part, displayName(part), changed, blocked);
    }
    return list;
}

QVariantList Backend::slotList() const {
    const QList<Part> planned = plannedParts(m_machine, m_plan);
    const auto found = findings();
    QVariantList list;
    auto blocked = [&](const QString &slot) {
        for (const Finding &finding : found)
            if (finding.slot == slot && finding.severity == "block")
                return true;
        return false;
    };
    auto plannedName = [&](const QString &slot, const QString &fallback) {
        for (const Part &part : planned)
            if (part.slot == slot)
                return displayName(part);
        return fallback;
    };
    for (const Part &part : m_machine.parts) {
        const QString now = plannedName(part.slot, displayName(part));
        list << QVariantMap{{"slot", part.slot},
                            {"kind", part.kind},
                            {"label", slotLabel(part.slot, part.kind)},
                            {"installedName", displayName(part)},
                            {"plannedName", now},
                            {"changed", now != displayName(part)},
                            {"blocked", blocked(part.slot)},
                            {"empty", false}};
    }
    auto addRow = [&](const QString &slot, const QString &kind) {
        QString name;
        for (const Part &part : planned)
            if (part.slot == slot)
                name = displayName(part);
        list << QVariantMap{{"slot", slot},
                            {"kind", kind},
                            {"label", slotLabel(slot, kind)},
                            {"installedName", QString()},
                            {"plannedName", name},
                            {"changed", !name.isEmpty()},
                            {"blocked", blocked(slot)},
                            {"empty", name.isEmpty()}};
    };
    addRow("add-drive", "drive");
    addRow("add-gpu", "egpu");
    return list;
}

QString Backend::selectedSlot() const {
    const auto rows = slotList();
    if (m_selectedIndex < 0 || m_selectedIndex >= rows.size())
        return {};
    return rows.at(m_selectedIndex).toMap().value("slot").toString();
}

int Backend::indexOfSlot(const QString &slot) const {
    const auto rows = slotList();
    for (int i = 0; i < rows.size(); ++i)
        if (rows.at(i).toMap().value("slot").toString() == slot)
            return i;
    return -1;
}

QVariantList Backend::catalog() const {
    const QString slot = selectedSlot();
    QString kind;
    const auto rows = slotList();
    if (m_selectedIndex >= 0 && m_selectedIndex < rows.size())
        kind = rows.at(m_selectedIndex).toMap().value("kind").toString();
    QVariantList list;
    for (const Part &offer : catalogParts()) {
        if (!kindFits(slot, kind, offer.kind))
            continue;
        Plan trial = m_plan;
        if (slot.startsWith("add-")) {
            QStringList kept;
            for (const QString &id : trial.added) {
                const QString existing = catalogPart(id).kind;
                const bool sameAdd = slot == "add-gpu" ? existing == "gpu" || existing == "egpu" : existing == offer.kind;
                if (!sameAdd)
                    kept << id;
            }
            kept << offer.id;
            trial.added = kept;
        } else {
            trial.replacements.insert(slot, offer.id);
        }
        bool blocked = false;
        for (const Finding &finding : findingsFor(trial))
            if (finding.severity == "block" && finding.slot == slot)
                blocked = true;
        list << QVariantMap{{"id", offer.id}, {"name", displayName(offer)}, {"summary", summary(offer)}, {"blocked", blocked}};
    }
    return list;
}

int Backend::catalogIndex() const {
    const int count = catalog().size();
    if (count == 0)
        return -1;
    return qBound(0, m_catalogIndex, count - 1);
}

QString Backend::warningText() const {
    QStringList lines;
    for (const Finding &finding : findings())
        lines << findingText(finding);
    return lines.join("\n");
}

QString Backend::previewText() const {
    const auto offers = catalog();
    const int index = catalogIndex();
    if (index < 0)
        return {};
    const QString id = offers.at(index).toMap().value("id").toString();
    const QString slot = selectedSlot();
    if (m_plan.replacements.value(slot) == id || m_plan.added.contains(id))
        return {};
    Plan trial = m_plan;
    if (slot.startsWith("add-")) {
        QStringList kept;
        const QString offerKind = catalogPart(id).kind;
        for (const QString &existing : trial.added) {
            const QString kind = catalogPart(existing).kind;
            const bool sameAdd = slot == "add-gpu" ? kind == "gpu" || kind == "egpu" : kind == offerKind;
            if (!sameAdd)
                kept << existing;
        }
        kept << id;
        trial.added = kept;
    } else {
        trial.replacements.insert(slot, id);
    }
    QStringList lines;
    for (const Finding &finding : findingsFor(trial))
        if (finding.slot == slot)
            lines << findingText(finding);
    if (lines.isEmpty())
        return {};
    return tr("If you swap: %1").arg(lines.constFirst());
}

bool Backend::blocked() const {
    for (const Finding &finding : findings())
        if (finding.severity == "block")
            return true;
    return false;
}

bool Backend::previewBlocked() const {
    const auto offers = catalog();
    const int index = catalogIndex();
    if (index < 0)
        return false;
    return offers.at(index).toMap().value("blocked").toBool();
}

QByteArray Backend::planBytes() const {
    QJsonObject object;
    object.insert("machine", machineTitle(m_machine));
    QJsonObject replacements;
    for (auto it = m_plan.replacements.cbegin(); it != m_plan.replacements.cend(); ++it)
        replacements.insert(it.key(), it.value());
    object.insert("replacements", replacements);
    QJsonArray added;
    for (const QString &id : m_plan.added)
        added.append(id);
    object.insert("added", added);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

void Backend::rememberSaved() {
    m_saved = planBytes();
}

bool Backend::dirty() const {
    return planBytes() != m_saved;
}

bool Backend::canRevert() const {
    const QString slot = selectedSlot();
    if (slot.startsWith("add-")) {
        for (const QString &id : m_plan.added) {
            const QString kind = catalogPart(id).kind;
            if (slot == "add-drive" && kind == "drive")
                return true;
            if (slot == "add-gpu" && (kind == "gpu" || kind == "egpu"))
                return true;
        }
        return false;
    }
    return m_plan.replacements.contains(slot);
}

QString Backend::actionLabel() const {
    return selectedSlot().startsWith("add-") ? tr("Add") : tr("Swap");
}

QString Backend::status() const {
    if (m_status == "saved")
        return tr("Saved");
    if (m_status == "save-failed")
        return tr("Could not save the plan.");
    return {};
}

void Backend::selectIndex(int index) {
    const int count = slotList().size();
    if (count == 0)
        return;
    const int next = qBound(0, index, count - 1);
    if (next == m_selectedIndex)
        return;
    m_selectedIndex = next;
    m_catalogIndex = 0;
    m_status.clear();
    emit changed();
}

void Backend::selectRelative(int delta) {
    selectIndex(m_selectedIndex + delta);
}

void Backend::selectSlot(const QString &slot) {
    const int index = indexOfSlot(slot);
    if (index >= 0)
        selectIndex(index);
}

void Backend::selectCatalog(int delta) {
    const int count = catalog().size();
    if (count == 0)
        return;
    const int next = qBound(0, catalogIndex() + delta, count - 1);
    if (next == m_catalogIndex)
        return;
    m_catalogIndex = next;
    emit changed();
}

void Backend::applyCatalog() {
    const auto offers = catalog();
    const int index = catalogIndex();
    if (index < 0)
        return;
    const QString id = offers.at(index).toMap().value("id").toString();
    const QString slot = selectedSlot();
    if (slot.isEmpty() || id.isEmpty())
        return;
    if (slot.startsWith("add-")) {
        const QString offerKind = catalogPart(id).kind;
        QStringList kept;
        for (const QString &existing : m_plan.added) {
            const QString kind = catalogPart(existing).kind;
            const bool sameAdd = slot == "add-gpu" ? kind == "gpu" || kind == "egpu" : kind == offerKind;
            if (!sameAdd)
                kept << existing;
        }
        kept << id;
        m_plan.added = kept;
    } else {
        m_plan.replacements.insert(slot, id);
    }
    m_status.clear();
    emit changed();
}

void Backend::revertSlot() {
    const QString slot = selectedSlot();
    if (slot.startsWith("add-")) {
        QStringList kept;
        for (const QString &id : m_plan.added) {
            const QString kind = catalogPart(id).kind;
            const bool drop = slot == "add-drive" ? kind == "drive" : kind == "gpu" || kind == "egpu";
            if (!drop)
                kept << id;
        }
        m_plan.added = kept;
    } else {
        m_plan.replacements.remove(slot);
    }
    m_status.clear();
    emit changed();
}

void Backend::resetPlan() {
    m_plan = {};
    m_status.clear();
    emit changed();
}

bool Backend::savePlan(const QString &path) {
    const QString target = path.isEmpty() ? m_planPath : path;
    if (target.isEmpty()) {
        m_status = "save-failed";
        emit changed();
        return false;
    }
    QDir().mkpath(QFileInfo(target).absolutePath());
    // Direct write is off so a directory that cannot hold a temp file fails
    // the save instead of truncating the plan and rewriting it in place.
    QSaveFile file(target);
    file.setDirectWriteFallback(false);
    const QByteArray bytes = planBytes();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        m_status = "save-failed";
        emit changed();
        return false;
    }
    m_planPath = target;
    rememberSaved();
    m_status = "saved";
    emit changed();
    return true;
}

bool Backend::applyDocument(const QJsonObject &object, bool quiet) {
    const QString machine = object.value("machine").toString();
    if (!machine.isEmpty() && machine != machineTitle(m_machine)) {
        m_extraNotice = "plan-other-machine";
        if (!quiet)
            m_status = "save-failed";
        emit changed();
        return false;
    }
    Plan plan;
    const QJsonObject replacements = object.value("replacements").toObject();
    for (auto it = replacements.begin(); it != replacements.end(); ++it)
        if (!catalogPart(it.value().toString()).id.isEmpty())
            plan.replacements.insert(it.key(), it.value().toString());
    for (const QJsonValue &id : object.value("added").toArray())
        if (!catalogPart(id.toString()).id.isEmpty())
            plan.added.append(id.toString());
    m_plan = plan;
    m_extraNotice.clear();
    rememberSaved();
    emit changed();
    return true;
}

bool Backend::loadPlan(const QString &path) {
    const QString target = path.isEmpty() ? m_planPath : path;
    QFile file(target);
    if (target.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        m_status = "save-failed";
        emit changed();
        return false;
    }
    return applyDocument(QJsonDocument::fromJson(file.readAll()).object(), false);
}

QString Backend::scanJson() const {
    QJsonArray parts;
    for (const Part &part : m_machine.parts) {
        parts.append(QJsonObject{{"slot", part.slot},
                                 {"kind", part.kind},
                                 {"name", part.name},
                                 {"socket", part.socket},
                                 {"soldered", part.soldered},
                                 {"memoryType", part.memoryType},
                                 {"formFactor", part.formFactor},
                                 {"interface", part.interface},
                                 {"capacityBytes", part.capacityBytes}});
    }
    const QJsonObject object{{"machine", machineTitle(m_machine)},
                             {"chassis", m_machine.chassis},
                             {"parts", parts},
                             {"limits",
                              QJsonObject{{"identified", m_machine.limits.identified},
                                          {"cpuSoldered", m_machine.limits.cpuSoldered},
                                          {"memoryType", m_machine.limits.memoryType},
                                          {"memorySlots", m_machine.limits.memorySlots},
                                          {"memoryMaxBytes", m_machine.limits.memoryMaxBytes},
                                          {"thunderbolt", m_machine.limits.thunderbolt}}},
                             {"notices", QJsonArray::fromStringList(m_machine.noticeCodes)}};
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString Backend::checkJson() const {
    QJsonArray warnings;
    bool ok = true;
    for (const Finding &finding : findings()) {
        if (finding.severity == "block")
            ok = false;
        warnings.append(QJsonObject{{"slot", finding.slot},
                                    {"severity", finding.severity},
                                    {"code", finding.code},
                                    {"message", findingText(finding)}});
    }
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"ok", ok}, {"warnings", warnings}}).toJson(QJsonDocument::Compact));
}

void Backend::retranslate() {
    emit changed();
}
