#include "cli.h"

#include "backend.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

namespace {

void print(FILE *stream, const QString &text) {
    fprintf(stream, "%s\n", qPrintable(text));
}

bool wantsJson(const QStringList &arguments) {
    return arguments.contains("--json");
}

QString planOption(const QStringList &arguments) {
    const int index = arguments.indexOf("--plan");
    return index >= 0 ? arguments.value(index + 1) : QString();
}

} // namespace

int runCli(const QStringList &arguments, Backend &backend) {
    const QString command = arguments.value(1);
    if (command == "--version" || command == "-v") {
        print(stdout, "parts 0.1.0");
        return 0;
    }
    if (command == "--help" || command == "-h" || command == "help") {
        print(stdout, "Usage: parts [open] [plan.json]\n"
                      "       parts scan [--json]\n"
                      "       parts check [--plan file] [--json]\n"
                      "\n"
                      "scan    Print the parts read from this computer.\n"
                      "check   Warn when the saved plan cannot work. Exits 1 if a swap cannot.\n"
                      "open    Show the computer. This is also the command with no arguments.");
        return 0;
    }
    if (command == "scan") {
        const QString json = backend.scanJson();
        if (wantsJson(arguments))
            fprintf(stdout, "%s\n", qPrintable(json));
        else {
            const QJsonObject object = QJsonDocument::fromJson(json.toUtf8()).object();
            print(stdout, object.value("machine").toString());
            for (const QJsonValue &part : object.value("parts").toArray())
                print(stdout, part.toObject().value("kind").toString() + "  " + part.toObject().value("name").toString());
        }
        return 0;
    }
    if (command == "check") {
        const QString path = planOption(arguments);
        if (!path.isEmpty() && !backend.loadPlan(path)) {
            print(stderr, path + ": the plan could not be read, or it is for another computer.");
            return 1;
        }
        const QString json = backend.checkJson();
        const QJsonObject object = QJsonDocument::fromJson(json.toUtf8()).object();
        if (wantsJson(arguments))
            fprintf(stdout, "%s\n", qPrintable(json));
        else {
            const QJsonArray warnings = object.value("warnings").toArray();
            if (warnings.isEmpty())
                print(stdout, "No warnings.");
            for (const QJsonValue &warning : warnings) {
                const QJsonObject item = warning.toObject();
                print(item.value("severity").toString() == "block" ? stderr : stdout,
                      item.value("severity").toString() + ": " + item.value("message").toString());
            }
        }
        return object.value("ok").toBool() ? 0 : 1;
    }
    print(stderr, "Unknown command. Use parts --help.");
    return 1;
}
