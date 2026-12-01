#include "machine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>

namespace {

QString readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).replace(QChar('\0'), QChar()).trimmed();
}

qint64 readNumber(const QString &path) {
    return readText(path).toLongLong();
}

bool isLaptopType(int type) {
    // SMBIOS chassis types for a portable machine. A tower, all-in-one, or
    // mini PC is drawn as a desktop even when the type is unusual.
    return type == 8 || type == 9 || type == 10 || type == 11 || type == 14 || type == 30 || type == 31
           || type == 32;
}

bool isDesktopType(int type) {
    return type == 3 || type == 4 || type == 5 || type == 6 || type == 7 || type == 13 || type == 15 || type == 16
           || type == 17 || type == 23 || type == 24 || type == 35 || type == 36;
}

QString chassisOf(int type) {
    if (isLaptopType(type))
        return "laptop";
    if (isDesktopType(type))
        return "desktop";
    return "unknown";
}

// Intel's U, Y, H, and G-suffix mobile parts, and AMD's laptop Ryzen parts, are
// soldered. Intel HX is the exception that uses a socket. The suffix is how
// the vendor names the package; it is not a guess about one board.
bool solderedCpu(const QString &name, const QString &chassis) {
    static const QRegularExpression hx("\\b[iI][3579]-\\d{4,5}HX\\b");
    if (hx.match(name).hasMatch())
        return false;
    static const QRegularExpression intelMobile("\\b[iI][3579]-\\d{4,5}(?:[UYH]|G[1-7])\\b");
    if (intelMobile.match(name).hasMatch())
        return true;
    if (chassis == "laptop" && name.contains("Ryzen", Qt::CaseInsensitive))
        return true;
    return false;
}

QString inferSocket(const QString &name) {
    static const QRegularExpression intel("\\b[iI][3579]-(\\d{4,5})");
    if (const auto match = intel.match(name); match.hasMatch()) {
        const int generation = match.captured(1).toInt() / 1000;
        if (generation >= 12 && generation <= 14)
            return "LGA1700";
        if (generation == 10 || generation == 11)
            return "LGA1200";
        if (generation == 8 || generation == 9)
            return "LGA1151";
    }
    static const QRegularExpression ryzen("\\bRyzen\\s+[3579]\\s+(\\d{4})\\b");
    if (const auto match = ryzen.match(name); match.hasMatch()) {
        const int series = match.captured(1).toInt() / 1000;
        if (series >= 7)
            return "AM5";
        if (series >= 1)
            return "AM4";
    }
    return {};
}

QString inferMemoryType(const QString &socket) {
    if (socket == "AM5")
        return "DDR5";
    if (socket == "AM4" || socket == "LGA1200" || socket == "LGA1151")
        return "DDR4";
    // LGA1700 boards ship with either DDR4 or DDR5. Leave it unread.
    return {};
}

// Dell Latitude 7300 Setup and Specifications: two DDR4 SODIMM slots, 32 GB
// maximum, listed options up to 16 GB per slot, DDR4-2400. Storage is listed
// as an M.2 2280 drive, PCIe or SATA, up to 1 TB. The processors Dell lists
// for the model are all soldered U-series parts. A second drive bay is not
// stated there, so it stays unknown.
Limits latitude7300Limits() {
    Limits limits;
    limits.identified = true;
    limits.reference = "Dell Latitude 7300 Setup and Specifications";
    limits.cpuSoldered = true;
    limits.memoryType = "DDR4";
    limits.memoryForm = "SODIMM";
    limits.memorySlots = 2;
    limits.memoryMaxBytes = 32LL * 1024 * 1024 * 1024;
    limits.memoryMaxPerSlot = 16LL * 1024 * 1024 * 1024;
    limits.driveForm = "M.2";
    limits.driveInterface = "NVMe/SATA";
    limits.driveMaxBytes = 1000LL * 1000 * 1000 * 1000;
    limits.gpuReplaceable = false;
    limits.chassis = "laptop";
    return limits;
}

Limits limitsFor(const QString &product) {
    if (product.contains("Latitude 7300", Qt::CaseInsensitive))
        return latitude7300Limits();
    return {};
}

QHash<QString, QString> loadPciIds(const QString &path) {
    QHash<QString, QString> names;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return names;
    QString vendor;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine());
        if (line.startsWith('#') || line.trimmed().isEmpty())
            continue;
        if (line.startsWith('\t')) {
            if (line.startsWith("\t\t") || vendor.isEmpty())
                continue;
            const QString id = line.mid(1, 4).toLower();
            names.insert(vendor + ":" + id, line.mid(5).trimmed());
        } else if (line.size() >= 6 && !line[0].isSpace()) {
            vendor = line.left(4).toLower();
            names.insert(vendor, line.mid(4).trimmed());
        }
    }
    return names;
}

QString shortGpuName(const QString &name) {
    static const QRegularExpression bracket("\\[([^\\]]+)\\]");
    const auto match = bracket.match(name);
    return match.hasMatch() ? match.captured(1) : name;
}

Part cpuFrom(const QString &cpuinfo, const QString &chassis) {
    Part cpu;
    cpu.id = "installed-cpu";
    cpu.slot = "cpu";
    cpu.kind = "cpu";
    cpu.source = "read";
    int cores = 0;
    int threads = 0;
    for (const QString &line : cpuinfo.split('\n')) {
        if (cpu.name.isEmpty() && line.startsWith("model name"))
            cpu.name = line.section(':', 1).trimmed();
        else if (cores == 0 && line.startsWith("cpu cores"))
            cores = line.section(':', 1).trimmed().toInt();
        else if (line.startsWith("processor"))
            ++threads;
    }
    if (cpu.name.isEmpty()) {
        cpu.name = "Processor";
        cpu.translateName = true;
    }
    cpu.soldered = solderedCpu(cpu.name, chassis);
    if (!cpu.soldered)
        cpu.socket = inferSocket(cpu.name);
    cpu.slotCount = cores;
    cpu.slotsUsed = threads;
    return cpu;
}

Part memoryFrom(qint64 kilobytes, const Limits &limits, const Part &cpu) {
    Part memory;
    memory.id = "installed-memory";
    memory.slot = "memory";
    memory.kind = "memory";
    memory.name = "Installed memory";
    memory.translateName = true;
    memory.capacityBytes = kilobytes * 1024;
    memory.source = "read";
    if (!limits.memoryType.isEmpty()) {
        memory.memoryType = limits.memoryType;
        memory.formFactor = limits.memoryForm;
        memory.source = "vendor";
    } else {
        const QString inferred = inferMemoryType(cpu.socket);
        if (!inferred.isEmpty()) {
            memory.memoryType = inferred;
            memory.source = "inferred";
        }
        if (limits.chassis == "laptop" || cpu.soldered)
            memory.formFactor = "SODIMM";
        else if (limits.chassis == "desktop")
            memory.formFactor = "DIMM";
    }
    return memory;
}

QString driveInterface(const QString &name, const QString &deviceLink) {
    if (name.startsWith("nvme") || deviceLink.contains("nvme"))
        return "NVMe";
    if (deviceLink.contains("usb"))
        return "USB";
    if (name.startsWith("sd") || name.startsWith("mmc"))
        return "SATA";
    return {};
}

QString driveForm(const QString &interface, int rotational) {
    if (interface == "NVMe")
        return "M.2";
    if (interface == "USB")
        return "external";
    if (interface == "SATA")
        return rotational ? "SATA" : "SATA";
    return {};
}

void readDrives(const QString &root, Machine *machine) {
    const QDir block(root + "/sys/block");
    if (!block.exists())
        return;
    int index = 0;
    const auto names = block.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        if (name.startsWith("loop") || name.startsWith("ram") || name.startsWith("zram") || name.startsWith("dm-")
            || name.startsWith("fd") || name.startsWith("sr"))
            continue;
        const QString dir = block.filePath(name);
        const QString link = QFile::symLinkTarget(dir + "/device");
        const QString interface = driveInterface(name, link);
        if (interface == "USB" || interface.isEmpty())
            continue;
        Part drive;
        drive.id = "installed-drive" + QString::number(index);
        drive.slot = "drive" + QString::number(index);
        drive.kind = "drive";
        drive.interface = interface;
        drive.formFactor = driveForm(interface, readNumber(dir + "/queue/rotational"));
        drive.capacityBytes = readNumber(dir + "/size") * 512;
        drive.name = readText(dir + "/device/model");
        if (drive.name.isEmpty()) {
            drive.name = interface == "NVMe" ? "NVMe drive" : "SATA drive";
            drive.translateName = true;
        }
        drive.source = "read";
        machine->parts.append(drive);
        ++index;
    }
}

void readGpus(const QString &root, const QHash<QString, QString> &pci, Machine *machine) {
    const QDir drm(root + "/sys/class/drm");
    if (!drm.exists())
        return;
    static const QRegularExpression card("^card\\d+$");
    int index = 0;
    for (const QString &name : drm.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!card.match(name).hasMatch())
            continue;
        const QString uevent = readText(drm.filePath(name + "/device/uevent"));
        QString pciId;
        QString pciClass;
        for (const QString &line : uevent.split('\n')) {
            if (line.startsWith("PCI_ID="))
                pciId = line.mid(7).trimmed().toLower();
            else if (line.startsWith("PCI_CLASS="))
                pciClass = line.mid(10).trimmed().toLower();
        }
        // 0300 is VGA, 0302 is a 3D controller. The uevent drops the leading
        // zero, so 030000 arrives as 30000. Other classes are not a GPU.
        QString cls = pciClass;
        if (cls.startsWith("0x"))
            cls = cls.mid(2);
        if (cls.size() == 5)
            cls.prepend('0');
        if (!cls.startsWith("0300") && !cls.startsWith("0302"))
            continue;
        Part gpu;
        gpu.id = "installed-gpu" + QString::number(index);
        gpu.slot = index == 0 ? "gpu" : "gpu" + QString::number(index);
        gpu.kind = "gpu";
        gpu.source = "read";
        gpu.interface = "integrated";
        const QString lookedUp = shortGpuName(pci.value(pciId));
        if (!lookedUp.isEmpty())
            gpu.name = lookedUp;
        else if (!pciId.isEmpty())
            gpu.name = pciId;
        else {
            gpu.name = "Graphics";
            gpu.translateName = true;
        }
        const bool integrated = pciId.startsWith("8086:") || gpu.name.contains("UHD") || gpu.name.contains("Iris")
                                || gpu.name.contains("Radeon Graphics");
        gpu.formFactor = integrated ? "integrated" : "discrete";
        if (!integrated)
            gpu.interface = "PCIe x16";
        machine->parts.append(gpu);
        ++index;
    }
}

Part *findKind(Machine *machine, const QString &kind) {
    for (Part &part : machine->parts)
        if (part.kind == kind)
            return &part;
    return nullptr;
}

const Part *findKind(const Machine &machine, const QString &kind) {
    for (const Part &part : machine.parts)
        if (part.kind == kind)
            return &part;
    return nullptr;
}

const Part *findSlot(const QList<Part> &parts, const QString &slot) {
    for (const Part &part : parts)
        if (part.slot == slot)
            return &part;
    return nullptr;
}

void applyKnownModel(Machine *machine) {
    Limits known = limitsFor(machine->product);
    if (!known.identified)
        return;
    known.thunderbolt = machine->limits.thunderbolt;
    machine->limits = known;
    machine->chassis = known.chassis;
    if (Part *cpu = findKind(machine, "cpu")) {
        cpu->soldered = known.cpuSoldered || cpu->soldered;
        if (cpu->soldered)
            cpu->socket.clear();
    }
    if (Part *memory = findKind(machine, "memory")) {
        memory->memoryType = known.memoryType;
        memory->formFactor = known.memoryForm;
        memory->source = "vendor";
    }
    if (known.gpuReplaceable == false)
        machine->limits.gpuReplaceable = false;
}

Part make(const QString &id, const QString &kind, const QString &name, bool translate = false) {
    Part part;
    part.id = id;
    part.kind = kind;
    part.name = name;
    part.translateName = translate;
    part.source = "catalog";
    return part;
}

qint64 gib(int gigabytes) {
    return qint64(gigabytes) * 1024 * 1024 * 1024;
}

qint64 tb(int terabytes) {
    return qint64(terabytes) * 1000 * 1000 * 1000 * 1000;
}

Limits effectiveLimits(const Machine &machine, const QList<Part> &planned) {
    Limits limits = machine.limits;
    if (limits.chassis.isEmpty())
        limits.chassis = machine.chassis;
    const Part *board = findSlot(planned, "board");
    const Part *installedBoard = findKind(machine, "board");
    if (!board || (installedBoard && board->id == installedBoard->id))
        return limits;
    limits.identified = true;
    limits.cpuSoldered = board->soldered;
    limits.memoryType = board->memoryType;
    limits.memoryForm = board->formFactor == "laptop" ? "SODIMM" : board->memoryType.isEmpty() ? QString() : "DIMM";
    if (board->formFactor == "SODIMM" || board->formFactor == "DIMM")
        limits.memoryForm = board->formFactor;
    // A catalog board carries its memory form in formFactor only when that is
    // the board form (ATX). The memory form is stored beside it.
    if (!board->memoryType.isEmpty() && board->formFactor != "SODIMM" && board->formFactor != "DIMM") {
        // Notebook boards in the catalog use formFactor "laptop" and SODIMM.
        if (board->formFactor == "laptop")
            limits.memoryForm = "SODIMM";
    }
    limits.memorySlots = board->slotCount;
    limits.memoryMaxBytes = board->maxCapacityBytes;
    limits.memoryMaxPerSlot = board->maxPerSlotBytes;
    limits.gpuReplaceable = board->formFactor != "laptop";
    limits.chassis = board->formFactor == "laptop" ? "laptop" : "desktop";
    limits.driveForm.clear();
    limits.driveInterface.clear();
    limits.driveMaxBytes = 0;
    limits.driveBays = -1;
    return limits;
}

QString boardSocket(const QList<Part> &planned, const Machine &machine) {
    if (const Part *board = findSlot(planned, "board"))
        if (!board->socket.isEmpty())
            return board->socket;
    if (const Part *cpu = findKind(machine, "cpu"))
        return cpu->socket;
    return {};
}

void addFinding(QList<Finding> *out, const QString &slot, const QString &severity, const QString &code,
                const QStringList &args = {}) {
    out->append(Finding{slot, severity, code, args});
}

bool samePart(const Part *installed, const Part &planned) {
    return installed && installed->id == planned.id;
}

} // namespace

Machine scanMachine(const QString &root) {
    Machine machine;
    const QString dmi = root + "/sys/class/dmi/id";
    machine.vendor = readText(dmi + "/sys_vendor");
    machine.product = readText(dmi + "/product_name");
    machine.boardVendor = readText(dmi + "/board_vendor");
    machine.boardName = readText(dmi + "/board_name");
    machine.chassisType = readText(dmi + "/chassis_type").toInt();
    machine.chassis = chassisOf(machine.chassisType);

    // The firmware table that lists each memory module is root-only on a
    // normal install. Say so, and show the kernel's total instead of a slot
    // diagram that would be made up.
    machine.memoryModulesRead = QFileInfo(root + "/sys/firmware/dmi/tables/DMI").isReadable();
    if (!machine.memoryModulesRead)
        machine.noticeCodes << "memory-modules-unread";

    machine.limits.chassis = machine.chassis;
    machine.limits.thunderbolt = QDir(root + "/sys/bus/thunderbolt/devices").exists()
                                 && QDir(root + "/sys/bus/thunderbolt/devices")
                                        .entryList(QDir::Dirs | QDir::NoDotAndDotDot)
                                        .size()
                                    > 0;
    machine.limits.gpuReplaceable = machine.chassis != "laptop";

    const QString cpuinfo = readText(root + "/proc/cpuinfo");
    if (!cpuinfo.isEmpty())
        machine.parts.append(cpuFrom(cpuinfo, machine.chassis));

    const qint64 memoryKilobytes = readText(root + "/proc/meminfo").section("MemTotal:", 1).section('\n', 0, 0).trimmed().split(' ').value(0).toLongLong();
    if (memoryKilobytes > 0)
        machine.parts.append(memoryFrom(memoryKilobytes, machine.limits, cpuFrom(cpuinfo, machine.chassis)));

    QString pciPath = root + "/usr/share/hwdata/pci.ids";
    if (!QFileInfo::exists(pciPath))
        pciPath = "/usr/share/hwdata/pci.ids";
    readGpus(root, loadPciIds(pciPath), &machine);
    readDrives(root, &machine);

    Part board;
    board.id = "installed-board";
    board.slot = "board";
    board.kind = "board";
    board.source = "read";
    board.soldered = false;
    if (const Part *cpu = findKind(machine, "cpu"))
        board.soldered = cpu->soldered;
    if (!machine.boardVendor.isEmpty() && !machine.boardName.isEmpty())
        board.name = machine.boardVendor + " " + machine.boardName;
    else if (!machine.boardName.isEmpty())
        board.name = machine.boardName;
    else {
        board.name = "Board";
        board.translateName = true;
    }
    board.formFactor = machine.chassis == "laptop" ? "laptop" : machine.chassis == "desktop" ? "desktop" : QString();
    machine.parts.prepend(board);

    applyKnownModel(&machine);
    if (machine.limits.memoryType.isEmpty()) {
        if (const Part *memory = findKind(machine, "memory"))
            if (memory->source == "inferred")
                machine.noticeCodes << "memory-type-inferred";
    }
    return machine;
}

QList<Part> catalogParts() {
    QList<Part> parts;
    auto add = [&](Part part) { parts.append(part); };

    Part i5 = make("cpu-12400", "cpu", "Intel Core i5-12400");
    i5.socket = "LGA1700";
    i5.tdpWatts = 65;
    add(i5);
    Part i7 = make("cpu-12700", "cpu", "Intel Core i7-12700");
    i7.socket = "LGA1700";
    i7.tdpWatts = 65;
    add(i7);
    Part i7k = make("cpu-13700k", "cpu", "Intel Core i7-13700K");
    i7k.socket = "LGA1700";
    i7k.tdpWatts = 125;
    add(i7k);
    Part r5 = make("cpu-7600", "cpu", "AMD Ryzen 5 7600");
    r5.socket = "AM5";
    r5.tdpWatts = 65;
    r5.memoryType = "DDR5";
    add(r5);
    Part r7 = make("cpu-7700", "cpu", "AMD Ryzen 7 7700");
    r7.socket = "AM5";
    r7.tdpWatts = 65;
    r7.memoryType = "DDR5";
    add(r7);

    auto memory = [&](const QString &id, const QString &name, const QString &type, const QString &form, int gigabytes,
                      int used, int perSlot) {
        Part part = make(id, "memory", name);
        part.memoryType = type;
        part.formFactor = form;
        part.capacityBytes = gib(gigabytes);
        part.slotsUsed = used;
        part.maxPerSlotBytes = gib(perSlot);
        add(part);
    };
    memory("mem-8-ddr4-so", "8 GB DDR4 SODIMM", "DDR4", "SODIMM", 8, 1, 8);
    memory("mem-16-ddr4-so", "16 GB DDR4 SODIMM", "DDR4", "SODIMM", 16, 1, 16);
    memory("mem-32-ddr4-so", "32 GB DDR4 SODIMM, 2 x 16", "DDR4", "SODIMM", 32, 2, 16);
    memory("mem-32-ddr4-so-1", "32 GB DDR4 SODIMM, 1 x 32", "DDR4", "SODIMM", 32, 1, 32);
    memory("mem-16-ddr4-dimm", "16 GB DDR4 DIMM", "DDR4", "DIMM", 16, 1, 16);
    memory("mem-32-ddr4-dimm", "32 GB DDR4 DIMM, 2 x 16", "DDR4", "DIMM", 32, 2, 16);
    memory("mem-32-ddr5-so", "32 GB DDR5 SODIMM, 2 x 16", "DDR5", "SODIMM", 32, 2, 16);
    memory("mem-32-ddr5-dimm", "32 GB DDR5 DIMM, 2 x 16", "DDR5", "DIMM", 32, 2, 16);
    memory("mem-64-ddr5-dimm", "64 GB DDR5 DIMM, 2 x 32", "DDR5", "DIMM", 64, 2, 32);

    Part rtx = make("gpu-4060", "gpu", "NVIDIA GeForce RTX 4060");
    rtx.interface = "PCIe x16";
    rtx.formFactor = "desktop";
    rtx.tdpWatts = 115;
    add(rtx);
    Part rx = make("gpu-7600", "gpu", "AMD Radeon RX 7600");
    rx.interface = "PCIe x16";
    rx.formFactor = "desktop";
    rx.tdpWatts = 165;
    add(rx);
    Part egpu = make("gpu-egpu", "egpu", "Thunderbolt eGPU enclosure", true);
    egpu.interface = "Thunderbolt";
    egpu.formFactor = "external";
    add(egpu);

    auto drive = [&](const QString &id, const QString &name, const QString &interface, const QString &form, int terabytes) {
        Part part = make(id, "drive", name);
        part.interface = interface;
        part.formFactor = form;
        part.capacityBytes = tb(terabytes);
        add(part);
    };
    drive("drv-1tb-nvme", "1 TB M.2 NVMe SSD", "NVMe", "M.2", 1);
    drive("drv-2tb-nvme", "2 TB M.2 NVMe SSD", "NVMe", "M.2", 2);
    drive("drv-4tb-nvme", "4 TB M.2 NVMe SSD", "NVMe", "M.2", 4);
    drive("drv-1tb-sata-m2", "1 TB M.2 SATA SSD", "SATA", "M.2", 1);
    drive("drv-1tb-sata-25", "1 TB 2.5-inch SATA SSD", "SATA", "2.5-inch", 1);

    Part atx = make("board-lga1700", "board", "ATX motherboard, LGA1700, DDR5", true);
    atx.socket = "LGA1700";
    atx.memoryType = "DDR5";
    atx.formFactor = "ATX";
    atx.slotCount = 4;
    atx.maxCapacityBytes = gib(128);
    atx.maxPerSlotBytes = gib(32);
    add(atx);
    Part am5 = make("board-am5", "board", "microATX motherboard, AM5, DDR5", true);
    am5.socket = "AM5";
    am5.memoryType = "DDR5";
    am5.formFactor = "mATX";
    am5.slotCount = 4;
    am5.maxCapacityBytes = gib(128);
    am5.maxPerSlotBytes = gib(32);
    add(am5);
    Part notebook = make("board-laptop", "board", "Notebook board, soldered processor, DDR4 SODIMM", true);
    notebook.soldered = true;
    notebook.memoryType = "DDR4";
    notebook.formFactor = "laptop";
    notebook.slotCount = 2;
    notebook.maxCapacityBytes = gib(32);
    notebook.maxPerSlotBytes = gib(16);
    add(notebook);
    return parts;
}

Part catalogPart(const QString &id) {
    for (const Part &part : catalogParts())
        if (part.id == id)
            return part;
    return {};
}

QString machineTitle(const Machine &machine) {
    if (!machine.vendor.isEmpty() && !machine.product.isEmpty())
        return machine.vendor + " " + machine.product;
    if (!machine.product.isEmpty())
        return machine.product;
    if (!machine.boardName.isEmpty())
        return machine.boardName;
    return {};
}

QList<Part> plannedParts(const Machine &machine, const Plan &plan) {
    QList<Part> parts;
    for (const Part &installed : machine.parts) {
        Part part = installed;
        if (plan.replacements.contains(installed.slot)) {
            Part chosen = catalogPart(plan.replacements.value(installed.slot));
            if (!chosen.id.isEmpty()) {
                chosen.slot = installed.slot;
                part = chosen;
            }
        }
        parts.append(part);
    }
    for (const QString &id : plan.added) {
        Part chosen = catalogPart(id);
        if (chosen.id.isEmpty())
            continue;
        if (chosen.kind == "egpu" || chosen.kind == "gpu")
            chosen.slot = "add-gpu";
        else if (chosen.kind == "drive")
            chosen.slot = "add-drive";
        else
            chosen.slot = "add-" + chosen.kind;
        parts.append(chosen);
    }
    return parts;
}

QString plannedChassis(const Machine &machine, const Plan &plan) {
    return effectiveLimits(machine, plannedParts(machine, plan)).chassis;
}

QList<Finding> checkPlan(const Machine &machine, const Plan &plan) {
    const QList<Part> planned = plannedParts(machine, plan);
    const Limits limits = effectiveLimits(machine, planned);
    QList<Finding> findings;
    const bool boardChanged = plan.replacements.contains("board");

    if (const Part *cpu = findSlot(planned, "cpu")) {
        const Part *installed = findKind(machine, "cpu");
        const bool cpuChanged = !samePart(installed, *cpu);
        // A soldered processor cannot be lifted out. Replacing it while the
        // board stays, or carrying it onto a new board, is the same failure.
        const bool stuck = cpu->soldered || (installed && installed->soldered && !boardChanged);
        if ((cpuChanged && stuck) || (boardChanged && cpu->soldered))
            addFinding(&findings, "cpu", "block", "cpu-soldered");
        else if (cpuChanged || boardChanged) {
            const QString have = boardSocket(planned, machine);
            if (!cpu->socket.isEmpty() && !have.isEmpty() && cpu->socket != have)
                addFinding(&findings, "cpu", "block", "socket-mismatch", {cpu->socket, have});
            else if (cpuChanged && (cpu->socket.isEmpty() || have.isEmpty()))
                addFinding(&findings, "cpu", "caution", "socket-unknown");
            if (cpuChanged && cpu->tdpWatts >= 125)
                addFinding(&findings, "cpu", "caution", "power-unknown", {QString::number(cpu->tdpWatts)});
        }
    }

    if (const Part *memory = findSlot(planned, "memory")) {
        const Part *installed = findKind(machine, "memory");
        // A new board can make the memory that is already there incompatible,
        // so the check runs when either one changes.
        if (!samePart(installed, *memory) || boardChanged) {
            const QString type = !limits.memoryType.isEmpty() ? limits.memoryType
                                 : installed ? installed->memoryType
                                             : QString();
            const bool typeKnown = limits.identified && !limits.memoryType.isEmpty();
            if (typeKnown && !memory->memoryType.isEmpty() && memory->memoryType != type)
                addFinding(&findings, "memory", "block", "memory-type", {memory->memoryType, type});
            else if (!typeKnown)
                addFinding(&findings, "memory", "caution", "memory-type-unknown");

            const QString form = !limits.memoryForm.isEmpty() ? limits.memoryForm
                                 : installed ? installed->formFactor
                                             : QString();
            if (limits.identified && !form.isEmpty() && !memory->formFactor.isEmpty() && memory->formFactor != form)
                addFinding(&findings, "memory", "block", "memory-form", {memory->formFactor, form});

            if (limits.memoryMaxBytes > 0 && memory->capacityBytes > limits.memoryMaxBytes)
                addFinding(&findings, "memory", "block", "memory-over-max",
                           {QString::number(memory->capacityBytes), QString::number(limits.memoryMaxBytes)});
            if (limits.memorySlots > 0 && memory->slotsUsed > limits.memorySlots)
                addFinding(&findings, "memory", "block", "memory-slots",
                           {QString::number(memory->slotsUsed), QString::number(limits.memorySlots)});
            const qint64 perModule = memory->slotsUsed > 0 ? memory->capacityBytes / memory->slotsUsed : memory->capacityBytes;
            if (limits.memoryMaxPerSlot > 0 && perModule > limits.memoryMaxPerSlot)
                addFinding(&findings, "memory", "block", "memory-per-slot",
                           {QString::number(perModule), QString::number(limits.memoryMaxPerSlot)});
            if (!samePart(installed, *memory) && !machine.memoryModulesRead)
                addFinding(&findings, "memory", "caution", "memory-unconfirmed");
        }
    }

    for (const Part &gpu : planned) {
        if (gpu.kind != "gpu" && gpu.kind != "egpu")
            continue;
        const Part *installed = findSlot(machine.parts, gpu.slot);
        if (gpu.kind == "egpu") {
            if (!machine.limits.thunderbolt)
                addFinding(&findings, gpu.slot, "block", "egpu-no-tb");
            else
                addFinding(&findings, gpu.slot, "caution", "egpu-external");
            continue;
        }
        if (gpu.slot == "add-gpu") {
            if (limits.chassis == "laptop")
                addFinding(&findings, gpu.slot, "block", "gpu-desktop-in-laptop");
            if (gpu.tdpWatts >= 75)
                addFinding(&findings, gpu.slot, "caution", "power-unknown", {QString::number(gpu.tdpWatts)});
            addFinding(&findings, gpu.slot, "caution", "clearance");
            continue;
        }
        if (installed && installed->id == gpu.id)
            continue;
        const bool laptop = limits.chassis == "laptop";
        if (gpu.formFactor == "desktop" && laptop)
            addFinding(&findings, gpu.slot, "block", "gpu-desktop-in-laptop");
        else if (laptop && !limits.gpuReplaceable)
            addFinding(&findings, gpu.slot, "block", "gpu-fixed");
        if (gpu.formFactor == "desktop")
            addFinding(&findings, gpu.slot, "caution", "clearance");
        if (gpu.tdpWatts >= 75)
            addFinding(&findings, gpu.slot, "caution", "power-unknown", {QString::number(gpu.tdpWatts)});
    }

    for (const Part &drive : planned) {
        if (drive.kind != "drive")
            continue;
        const Part *installed = findSlot(machine.parts, drive.slot);
        const bool added = drive.slot.startsWith("add-");
        if (!added && installed && installed->id == drive.id)
            continue;
        const QString bayForm = !limits.driveForm.isEmpty() ? limits.driveForm
                                 : installed && !installed->formFactor.isEmpty() ? installed->formFactor
                                                                                 : QString();
        const QString bayInterface = !limits.driveInterface.isEmpty() ? limits.driveInterface
                                      : installed ? installed->interface
                                                  : QString();
        if (!drive.formFactor.isEmpty() && !bayForm.isEmpty() && drive.formFactor != "M.2" && bayForm == "M.2")
            addFinding(&findings, drive.slot, "block", "drive-form", {drive.formFactor, bayForm});
        else if (!drive.formFactor.isEmpty() && drive.formFactor != "M.2" && bayForm.isEmpty() && !added)
            addFinding(&findings, drive.slot, "caution", "drive-form-unknown", {drive.formFactor});
        if (!drive.interface.isEmpty() && !bayInterface.isEmpty() && bayInterface != "NVMe/SATA"
            && drive.interface != bayInterface && drive.formFactor == "M.2")
            addFinding(&findings, drive.slot, "caution", "drive-interface", {drive.interface, bayInterface});
        if (added) {
            const int occupied = std::count_if(machine.parts.begin(), machine.parts.end(),
                                               [](const Part &part) { return part.kind == "drive"; });
            if (limits.driveBays >= 0 && occupied >= limits.driveBays)
                addFinding(&findings, drive.slot, "block", "drive-bay-full");
            else
                addFinding(&findings, drive.slot, "caution", "drive-bay");
        }
        if (limits.driveMaxBytes > 0 && drive.capacityBytes > limits.driveMaxBytes)
            addFinding(&findings, drive.slot, "caution", "drive-over-spec",
                       {QString::number(drive.capacityBytes), QString::number(limits.driveMaxBytes)});
    }

    if (const Part *board = findSlot(planned, "board")) {
        const Part *installed = findKind(machine, "board");
        if (!samePart(installed, *board) && machine.chassis == "laptop"
            && board->formFactor != "laptop" && !board->formFactor.isEmpty())
            addFinding(&findings, "board", "block", "board-form", {board->formFactor});
    }
    return findings;
}
