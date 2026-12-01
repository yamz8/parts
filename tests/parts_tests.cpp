#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

bool put(const QString &root, const QString &path, const QByteArray &data) {
    const QString full = root + path;
    QDir().mkpath(QFileInfo(full).absolutePath());
    return write(full, data);
}

bool writeLaptop(const QString &root) {
    return put(root, "/sys/class/dmi/id/sys_vendor", "Dell Inc.")
           && put(root, "/sys/class/dmi/id/product_name", "Latitude 7300")
           && put(root, "/sys/class/dmi/id/board_vendor", "Dell Inc.")
           && put(root, "/sys/class/dmi/id/board_name", "0PYRY5")
           && put(root, "/sys/class/dmi/id/chassis_type", "10")
           && put(root, "/proc/cpuinfo",
                  "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i7-8665U CPU @ 1.90GHz\ncpu cores\t: 4\n"
                  "processor\t: 1\nmodel name\t: Intel(R) Core(TM) i7-8665U CPU @ 1.90GHz\ncpu cores\t: 4\n")
           && put(root, "/proc/meminfo", "MemTotal:       16384000 kB\n")
           && put(root, "/sys/class/drm/card0/device/uevent", "PCI_ID=8086:3EA0\nPCI_CLASS=30000\n")
           && put(root, "/usr/share/hwdata/pci.ids",
                  "8086  Intel Corporation\n\t3ea0  WhiskeyLake-U GT2 [UHD Graphics 620]\n")
           && put(root, "/sys/block/nvme0n1/size", "1000215216")
           && put(root, "/sys/block/nvme0n1/device/model", "KXG60ZNV512G NVMe TOSHIBA 512GB")
           && put(root, "/sys/block/nvme0n1/queue/rotational", "0") && QDir().mkpath(root + "/sys/bus/thunderbolt/devices/0-0");
}

bool writeDesktop(const QString &root) {
    return put(root, "/sys/class/dmi/id/sys_vendor", "Example")
           && put(root, "/sys/class/dmi/id/product_name", "Test Tower")
           && put(root, "/sys/class/dmi/id/board_vendor", "Example") && put(root, "/sys/class/dmi/id/board_name", "BOARD")
           && put(root, "/sys/class/dmi/id/chassis_type", "3")
           && put(root, "/proc/cpuinfo", "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i5-12400\ncpu cores\t: 6\n")
           && put(root, "/proc/meminfo", "MemTotal:       16384000 kB\n");
}

bool hasCode(const QList<Finding> &findings, const QString &code, const QString &severity = {}) {
    for (const Finding &finding : findings)
        if (finding.code == code && (severity.isEmpty() || finding.severity == severity))
            return true;
    return false;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class PartsTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void scanReadsANotebook() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        QCOMPARE(machineTitle(machine), QString("Dell Inc. Latitude 7300"));
        QCOMPARE(machine.chassis, QString("laptop"));
        QVERIFY(machine.limits.identified);
        QVERIFY(machine.limits.cpuSoldered);
        QCOMPARE(machine.limits.memorySlots, 2);
        QVERIFY(machine.limits.thunderbolt);
        QVERIFY(!machine.memoryModulesRead);
        const Part *cpu = nullptr;
        const Part *gpu = nullptr;
        const Part *drive = nullptr;
        for (const Part &part : machine.parts) {
            if (part.kind == "cpu")
                cpu = &part;
            if (part.kind == "gpu")
                gpu = &part;
            if (part.kind == "drive")
                drive = &part;
        }
        QVERIFY(cpu && cpu->soldered);
        QVERIFY(gpu);
        QCOMPARE(gpu->name, QString("UHD Graphics 620"));
        QVERIFY(drive);
        QCOMPARE(drive->interface, QString("NVMe"));
        QVERIFY(drive->capacityBytes > 400LL * 1000 * 1000 * 1000);
    }

    void solderedProcessorCannotBeSwapped() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("cpu", "cpu-12400");
        const auto findings = checkPlan(machine, plan);
        QVERIFY(hasCode(findings, "cpu-soldered", "block"));
    }

    void ddr5DoesNotFitThisModel() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("memory", "mem-32-ddr5-so");
        QVERIFY(hasCode(checkPlan(machine, plan), "memory-type", "block"));
    }

    void oneModuleOverTheListedSlotIsBlocked() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("memory", "mem-32-ddr4-so-1");
        QVERIFY(hasCode(checkPlan(machine, plan), "memory-per-slot", "block"));
    }

    void matchingKitIsOnlyUnconfirmed() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("memory", "mem-32-ddr4-so");
        const auto findings = checkPlan(machine, plan);
        QVERIFY(hasCode(findings, "memory-unconfirmed", "caution"));
        QVERIFY(!hasCode(findings, "memory-type", "block"));
        QVERIFY(!hasCode(findings, "memory-per-slot", "block"));
        QVERIFY(!hasCode(findings, "memory-over-max", "block"));
    }

    void sataDiskDoesNotFitTheBay() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("drive0", "drv-1tb-sata-25");
        QVERIFY(hasCode(checkPlan(machine, plan), "drive-form", "block"));
    }

    void largerNvmeIsNotAListedOption() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("drive0", "drv-2tb-nvme");
        const auto findings = checkPlan(machine, plan);
        QVERIFY(hasCode(findings, "drive-over-spec", "caution"));
        QVERIFY(!hasCode(findings, "drive-form", "block"));
    }

    void externalGpuNeedsThunderbolt() {
        QTemporaryDir dir;
        QVERIFY(writeDesktop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        QVERIFY(!machine.limits.thunderbolt);
        Plan plan;
        plan.added << "gpu-egpu";
        QVERIFY(hasCode(checkPlan(machine, plan), "egpu-no-tb", "block"));
    }

    void externalGpuStaysExternal() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.added << "gpu-egpu";
        QVERIFY(hasCode(checkPlan(machine, plan), "egpu-external", "caution"));
        QVERIFY(!hasCode(checkPlan(machine, plan), "egpu-no-tb"));
    }

    void atxBoardDoesNotFitANotebook() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan plan;
        plan.replacements.insert("board", "board-lga1700");
        plan.replacements.insert("cpu", "cpu-12700");
        plan.replacements.insert("memory", "mem-32-ddr5-dimm");
        const auto findings = checkPlan(machine, plan);
        QVERIFY(hasCode(findings, "board-form", "block"));
        QVERIFY(!hasCode(findings, "cpu-soldered"));
        QVERIFY(!hasCode(findings, "socket-mismatch"));
    }

    void desktopSocketMustMatch() {
        QTemporaryDir dir;
        QVERIFY(writeDesktop(dir.path()));
        const Machine machine = scanMachine(dir.path());
        Plan mismatch;
        mismatch.replacements.insert("cpu", "cpu-7600");
        QVERIFY(hasCode(checkPlan(machine, mismatch), "socket-mismatch", "block"));
        Plan match;
        match.replacements.insert("cpu", "cpu-12700");
        const auto findings = checkPlan(machine, match);
        QVERIFY(!hasCode(findings, "socket-mismatch"));
        QVERIFY(!hasCode(findings, "cpu-soldered"));
    }

    void saveRoundTripAndRevertingIsClean() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const QString path = dir.filePath("plan.json");
        Backend backend(dir.path(), path);
        backend.selectSlot("memory");
        backend.applyCatalog();
        QVERIFY(backend.dirty());
        QVERIFY(backend.savePlan(path));
        QVERIFY(!backend.dirty());
        QCOMPARE(backend.status(), QString("Saved"));

        Backend again(dir.path(), path);
        QVERIFY(!again.dirty());
        again.selectSlot("memory");
        QVERIFY(again.canRevert());
        again.revertSlot();
        QVERIFY(again.dirty());
        again.resetPlan();
        QVERIFY(again.dirty());
        QVERIFY(again.savePlan(path));
        QVERIFY(!again.dirty());
    }

    void planForAnotherComputerIsLeftUnused() {
        QTemporaryDir dir;
        QVERIFY(writeLaptop(dir.path()));
        const QString path = dir.filePath("plan.json");
        QVERIFY(write(path, R"({"machine":"Other Tower","replacements":{"cpu":"cpu-12400"},"added":[]})"));
        Backend backend(dir.path(), path);
        QVERIFY(backend.notice().contains("another computer"));
        QVERIFY(!backend.blocked());
        QVERIFY(!backend.dirty());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        QVERIFY(writeLaptop(dir.path()));
        Backend backend(dir.path());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *machineName = item(window->contentItem(), "machineName");
        QVERIFY(machineName);
        QCOMPARE(machineName->property("text").toString(), QString("Dell Inc. Latitude 7300"));
        auto *selected = item(window->contentItem(), "selectedLabel");
        QVERIFY(selected);
        QCOMPARE(selected->property("text").toString(), QString("Memory"));

        // Up from memory lands on the processor. Space swaps in the highlighted
        // part, which cannot leave a soldered board.
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(selected->property("text").toString(), QString("Processor"));
        QTest::keyClick(window, Qt::Key_Space);
        auto *warningLabel = item(window->contentItem(), "warnings");
        QVERIFY(warningLabel);
        QVERIFY(warningLabel->property("text").toString().contains("soldered"));
        QVERIFY(backend.blocked());

        // The caption reads on the accent: black on the fallback yellow.
        auto *button = item(window->contentItem(), "swapButton");
        QVERIFY(button);
        QCOMPARE(button->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        auto *quitDialog = window->findChild<QObject *>("quitDialog");
        QTest::keyClick(window, Qt::Key_Q);
        QTRY_VERIFY(quitDialog->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!quitDialog->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(PartsTests)
#include "parts_tests.moc"
