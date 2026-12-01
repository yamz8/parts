#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantList>

#include "machine.h"

// The window's view of one computer: what was read, the plan, and whether a
// swap can work. Strings the window shows are translated here, and again when
// the language changes, so a saved sentence never stays in the old language.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString machineName READ machineName NOTIFY changed)
    Q_PROPERTY(QString chassis READ chassis NOTIFY changed)
    Q_PROPERTY(QString plannedChassis READ plannedChassis NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY changed)
    Q_PROPERTY(QVariantList slotList READ slotList NOTIFY changed)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY changed)
    Q_PROPERTY(QVariantList planned READ planned NOTIFY changed)
    Q_PROPERTY(int selectedIndex READ selectedIndex NOTIFY changed)
    Q_PROPERTY(QString selectedSlot READ selectedSlot NOTIFY changed)
    Q_PROPERTY(QVariantList catalog READ catalog NOTIFY changed)
    Q_PROPERTY(int catalogIndex READ catalogIndex NOTIFY changed)
    Q_PROPERTY(QString warningText READ warningText NOTIFY changed)
    Q_PROPERTY(QString previewText READ previewText NOTIFY changed)
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed)
    Q_PROPERTY(bool previewBlocked READ previewBlocked NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool canRevert READ canRevert NOTIFY changed)
    Q_PROPERTY(QString actionLabel READ actionLabel NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    // An empty root scans this computer. Tests pass a fake sysfs tree. An empty
    // plan path does not touch the saved plan, so a test cannot load the user's.
    explicit Backend(const QString &root = {}, const QString &planPath = {}, QObject *parent = nullptr);

    static QString defaultPlanPath();

    QString machineName() const;
    QString chassis() const;
    QString plannedChassis() const;
    QString notice() const;
    QVariantList slotList() const;
    QVariantList installed() const;
    QVariantList planned() const;
    int selectedIndex() const { return m_selectedIndex; }
    QString selectedSlot() const;
    QVariantList catalog() const;
    int catalogIndex() const;
    QString warningText() const;
    QString previewText() const;
    bool blocked() const;
    bool previewBlocked() const;
    bool dirty() const;
    bool canRevert() const;
    QString actionLabel() const;
    QString status() const;

    Q_INVOKABLE void selectIndex(int index);
    Q_INVOKABLE void selectRelative(int delta);
    Q_INVOKABLE void selectSlot(const QString &slot);
    Q_INVOKABLE void selectCatalog(int delta);
    Q_INVOKABLE void applyCatalog();
    Q_INVOKABLE void revertSlot();
    Q_INVOKABLE void resetPlan();
    Q_INVOKABLE bool savePlan(const QString &path);
    Q_INVOKABLE bool loadPlan(const QString &path);
    Q_INVOKABLE QString scanJson() const;
    Q_INVOKABLE QString checkJson() const;
    Q_INVOKABLE void retranslate();

signals:
    void changed();

private:
    QString displayName(const Part &part) const;
    QString slotLabel(const QString &slot, const QString &kind) const;
    QString summary(const Part &part) const;
    QString findingText(const Finding &finding) const;
    QString formatBytes(qint64 bytes) const;
    QList<Finding> findings() const;
    QList<Finding> findingsFor(const Plan &plan) const;
    QByteArray planBytes() const;
    bool applyDocument(const QJsonObject &object, bool quiet);
    void rememberSaved();
    int indexOfSlot(const QString &slot) const;

    Machine m_machine;
    Plan m_plan;
    QString m_planPath;
    QByteArray m_saved;
    int m_selectedIndex = 0;
    int m_catalogIndex = 0;
    QString m_status;
    QString m_extraNotice;
};
