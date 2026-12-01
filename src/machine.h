#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// A part either read from this computer or offered as a swap. Specs stay empty
// when they were not read and not published for this model, so a check can say
// "not confirmed" instead of inventing a socket or a slot count.
struct Part {
    QString id;
    QString slot;
    QString kind;
    QString name;
    // Generic names are translated at the edge. Brand and spec names are not.
    bool translateName = false;
    QString socket;
    bool soldered = false;
    QString memoryType;
    QString formFactor;
    qint64 capacityBytes = 0;
    qint64 maxCapacityBytes = 0;
    int slotCount = -1;
    int slotsUsed = 1;
    qint64 maxPerSlotBytes = 0;
    QString interface;
    int tdpWatts = 0;
    QString source;
};

// Limits that come from a vendor specification for an identified model, or
// from what the scan itself found (a bay that already holds an NVMe drive).
// Negative or empty means it was not established.
struct Limits {
    bool identified = false;
    QString reference;
    bool cpuSoldered = false;
    QString memoryType;
    QString memoryForm;
    int memorySlots = -1;
    qint64 memoryMaxBytes = 0;
    qint64 memoryMaxPerSlot = 0;
    int driveBays = -1;
    qint64 driveMaxBytes = 0;
    QString driveForm;
    QString driveInterface;
    bool gpuReplaceable = true;
    bool thunderbolt = false;
    QString chassis;
};

struct Machine {
    QString vendor;
    QString product;
    QString boardVendor;
    QString boardName;
    QString chassis;
    int chassisType = 0;
    bool memoryModulesRead = false;
    Limits limits;
    QList<Part> parts;
    QStringList noticeCodes;
};

struct Plan {
    QMap<QString, QString> replacements;
    QStringList added;
};

struct Finding {
    QString slot;
    QString severity;
    QString code;
    QStringList args;
};

Machine scanMachine(const QString &root);
QList<Part> catalogParts();
Part catalogPart(const QString &id);
QString machineTitle(const Machine &machine);
QList<Part> plannedParts(const Machine &machine, const Plan &plan);
QList<Finding> checkPlan(const Machine &machine, const Plan &plan);
QString plannedChassis(const Machine &machine, const Plan &plan);
