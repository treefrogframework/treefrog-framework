/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "controllergenerator.h"
#include "erbgenerator.h"
#include "global.h"
#include "helpergenerator.h"
#include "mailergenerator.h"
#include "servicegenerator.h"
#include "modelgenerator.h"
#include "mongocommand.h"
#include "mongoobjgenerator.h"
#include "otamagenerator.h"
#include "vueservicegenerator.h"
#include "vueerbgenerator.h"
#include "vitevuegenerator.h"
#include "vitevueservicegenerator.h"
#include "projectfilegenerator.h"
#include "sqlobjgenerator.h"
#include "tableschema.h"
#include "util.h"
#include "validatorgenerator.h"
#include "websocketgenerator.h"
#include "apicontrollergenerator.h"
#include "apiservicegenerator.h"
#include <QtCore>
#include <memory>
#ifndef Q_CC_MSVC
#include <unistd.h>
#endif
#include <ctime>

constexpr auto D_CTRLS = QLatin1String("controllers/");
constexpr auto D_MODELS = QLatin1String("models/");
constexpr auto D_VIEWS = QLatin1String("views/");
constexpr auto D_HELPERS = QLatin1String("helpers/");

enum class SubCommand {
    Invalid,
    Help,
    New,
    Controller,
    Model,
    Helper,
    UserModel,
    SqlObject,
    //UpdateModel,
    MongoScaffold,
    MongoModel,
    WebSocketEndpoint,
    Api,
    Validator,
    Mailer,
    Scaffold,
    Delete,
    ShowDrivers,
    ShowDriverPath,
    ShowTables,
    ShowCollections,
};

enum class TemplateSystem {
    Invalid,
    Erb,
    Otama,
    Vue,
    Vite_Vue,
};

const QMap<QString, SubCommand> subCommands = {
    {"-h", SubCommand::Help},
    {"--help", SubCommand::Help},
    {"new", SubCommand::New},
    {"n", SubCommand::New},
    {"controller", SubCommand::Controller},
    {"c", SubCommand::Controller},
    {"model", SubCommand::Model},
    {"m", SubCommand::Model},
    {"helper", SubCommand::Helper},
    {"h", SubCommand::Helper},
    {"usermodel", SubCommand::UserModel},
    {"u", SubCommand::UserModel},
    {"sqlobject", SubCommand::SqlObject},
    {"o", SubCommand::SqlObject},
    {"mongoscaffold", SubCommand::MongoScaffold},
    {"ms", SubCommand::MongoScaffold},
    //{"updatemodel", SubCommand::UpdateModel},
    //{"um", SubCommand::UpdateModel},
    {"mongomodel", SubCommand::MongoModel},
    {"mm", SubCommand::MongoModel},
    {"websocket", SubCommand::WebSocketEndpoint},
    {"w", SubCommand::WebSocketEndpoint},
    {"api", SubCommand::Api},
    {"a", SubCommand::Api},
    {"validator", SubCommand::Validator},
    {"v", SubCommand::Validator},
    {"mailer", SubCommand::Mailer},
    {"l", SubCommand::Mailer},
    {"scaffold", SubCommand::Scaffold},
    {"s", SubCommand::Scaffold},
    {"delete", SubCommand::Delete},
    {"d", SubCommand::Delete},
    {"remove", SubCommand::Delete},
    {"r", SubCommand::Delete},
    {"--show-drivers", SubCommand::ShowDrivers},
    {"--show-driver-path", SubCommand::ShowDriverPath},
    {"--show-tables", SubCommand::ShowTables},
    {"--show-collections", SubCommand::ShowCollections},
};

const QMap<QString, TemplateSystem> templateSystemMap = {
    {"erb", TemplateSystem::Erb},
    {"otama", TemplateSystem::Otama},
    {"vue", TemplateSystem::Vue},  // Deprecated
    {"vite+vue", TemplateSystem::Vite_Vue},
};

const QStringList subDirs = {
    "controllers",
    "models",
    "models/objects",
    "models/sqlobjects",
    "models/mongoobjects",
    "views",
    "views/layouts",
    "views/mailer",
    "views/partial",
    "views/_src",
    "helpers",
    "config",
    "public",
    "public/images",
    "public/js",
    "public/css",
    "db",
    "lib",
    "log",
    "plugin",
    "script",
    "sql",
    "test",
    "tmp",
    "cmake",
};

const QStringList filePaths = {
    "appbase.pri",
    "controllers/controllers.pro",
    "controllers/applicationcontroller.h",
    "controllers/applicationcontroller.cpp",
    "models/models.pro",
#ifdef Q_OS_WIN
    "models/objects/_dummymodel.h",
    "models/objects/_dummymodel.cpp",
#endif
    "views/views.pro",
    "views/_src/_src.pro",
    "views/layouts/.trim_mode",
    "views/mailer/.trim_mode",
    "views/partial/.trim_mode",
    "helpers/helpers.pro",
    "helpers/applicationhelper.h",
    "helpers/applicationhelper.cpp",
    "config/application.ini",
    "config/database.ini",
    "config/development.ini",
    "config/internet_media_types.ini",
    "config/logger.ini",
    "config/mongodb.ini",
    "config/redis.ini",
    "config/memcached.ini",
    "config/routes.cfg",
    "config/validation.ini",
    "config/cache.ini",
    "public/403.html",
    "public/404.html",
    "public/413.html",
    "public/500.html",
    "script/JSXTransformer.js",
    "script/react.js",  // React
    "script/react-with-addons.js",  // React
    "script/react-dom-server.js",  // React
    // CMake
    "CMakeLists.txt",
    "cmake/CacheClean.cmake",
    "cmake/TargetCmake.cmake",
    "controllers/CMakeLists.txt",
    "models/CMakeLists.txt",
    "views/CMakeLists.txt",
    "helpers/CMakeLists.txt",
};

namespace {

const QString appIni = QLatin1String("config/application.ini");
const QString devIni = QLatin1String("config/development.ini");
QSettings appSettings(appIni, QSettings::IniFormat);
QSettings devSettings(devIni, QSettings::IniFormat);
TemplateSystem templateSystem = TemplateSystem::Invalid;


void usage()
{
    std::printf("usage: tspawn <subcommand> [args]\n\n"
                "Type 'tspawn --show-drivers' to show all the available database drivers for Qt.\n"
                "Type 'tspawn --show-driver-path' to show the path of database drivers for Qt.\n"
                "Type 'tspawn --show-tables' to show all tables to user in the setting of 'dev'.\n"
                "Type 'tspawn --show-collections' to show all collections in the MongoDB.\n\n"
                "Available subcommands:\n"
                "  new (n)         <application-name> [--template [erb | otama | vite+vue]]\n"
                "  scaffold (s)    <table-name> [model-name]\n"
                "  controller (c)  <controller-name> action [action ...]\n"
                "  model (m)       <table-name> [model-name]\n"
                "  helper (h)      <name>\n"
                "  usermodel (u)   <table-name> [username password [model-name]]\n"
                "  sqlobject (o)   <table-name> [model-name]\n"
                "  mongoscaffold (ms) <model-name>\n"
                "  mongomodel (mm) <model-name>\n"
                "  websocket (w)   <endpoint-name>\n"
                "  api (a)         <api-name>\n"
                "  validator (v)   <name>\n"
                "  mailer (l)      <mailer-name> action [action ...]\n"
                "  delete (d)      <table-name, helper-name or validator-name>\n"
    );
}


QStringList rmfiles(const QStringList &files, bool &allRemove, bool &quit, const QString &baseDir, const QString &proj = QString())
{
    QStringList rmd;

    // Removes files
    for (QStringListIterator i(files); i.hasNext();) {
        if (quit)
            break;

        const QString &fname = i.next();
        QFile file(baseDir + "/" + fname);
        if (!file.exists())
            continue;

        if (allRemove) {
            remove(file);
            rmd << fname;
            continue;
        }

        QTextStream stream(stdin);
        for (;;) {
            std::printf("  remove  %s? [ynaqh] ", qUtf8Printable(QDir::cleanPath(file.fileName())));

            QString line = stream.readLine().trimmed();
            if (line.isNull())
                break;

            if (line.isEmpty())
                continue;

            const QChar c = line[0];
            if (c == 'Y' || c == 'y') {
                remove(file);
                rmd << fname;
                break;

            } else if (c == 'N' || c == 'n') {
                break;

            } else if (c == 'A' || c == 'a') {
                allRemove = true;
                remove(file);
                rmd << fname;
                break;

            } else if (c == 'Q' || c == 'q') {
                quit = true;
                break;

            } else if (c == 'H' || c == 'h') {
                std::printf("   y - yes, remove\n");
                std::printf("   n - no, do not remove\n");
                std::printf("   a - all, remove this and all others\n");
                std::printf("   q - quit, abort\n");
                std::printf("   h - help, show this help\n\n");

            } else {
                // one more
            }
        }
    }

    if (!proj.isEmpty()) {
        // Updates the project file
        ProjectFileGenerator(baseDir + "/" + proj).remove(rmd);
    }

    return rmd;
}


QStringList rmfiles(const QStringList &files, const QString &baseDir, const QString &proj)
{
    bool allRemove = false;
    bool quit = false;
    return rmfiles(files, allRemove, quit, baseDir, proj);
}


// Returns a random string for a secret key. Uses the cryptographic random numbers
// of the OS, because a key made by a seeded engine can be found by trying the seeds.
QByteArray randomString(int length)
{
    constexpr auto ch = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    QByteArray ret;
    const int count = (int)strlen(ch);

    for (int i = 0; i < length; ++i) {
        ret += ch[QRandomGenerator::system()->bounded(count)];
    }
    return ret;
}


void warnVueDeprecated()
{
    std::fflush(stdout);  // Keeps the order of the messages
    qWarning("Warning: The template system 'vue' is deprecated and will be removed in the future. Use 'vite+vue' or 'erb'.");
}


// Returns true if Yarn can be executed. Another command of the same name, which
// the package 'cmdtest' of Debian has, is excluded by the version.
bool isYarnAvailable()
{
    const QString yarn = QStandardPaths::findExecutable("yarn");
    if (yarn.isEmpty()) {
        return false;
    }

    QProcess proc;
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.start(yarn, {"--version"});
    if (!proc.waitForFinished(30000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return false;
    }
    return QVersionNumber::fromString(QString::fromLatin1(proc.readAllStandardOutput()).trimmed()).majorVersion() >= 1;
}


// Creates the directory 'frontend' of Vite and Vue in the application
bool createFrontend(const QString &appName)
{
    constexpr int TIMEOUT_MSEC = 120 * 1000;
    constexpr int INSTALL_TIMEOUT_MSEC = 300 * 1000;

    std::printf("\nCreating the frontend by `yarn create vite` ...\n");
    std::fflush(stdout);

    QProcess proc;
    proc.setWorkingDirectory(appName);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.setStandardInputFile(QProcess::nullDevice());  // never wait for an answer
    proc.start(QStandardPaths::findExecutable("yarn"), {"create", "vite", "frontend", "--template", "vue", "--no-interactive"});

    const bool finished = proc.waitForFinished(TIMEOUT_MSEC);
    if (!finished) {
        proc.kill();
        proc.waitForFinished();
    }
    const QString dir = appName + "/frontend/";
    if (!finished || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0 || !QFile::exists(dir + "package.json")) {
        std::printf("%s\n", proc.readAll().constData());
        std::fflush(stdout);
        qCritical("Failed to create the frontend%s", finished ? "." : ": timed out.");
        qCritical("Check the network connection, remove the directory '%s' and try again.", qUtf8Printable(appName));
        return false;
    }
    std::printf("  created   %s\n", qUtf8Printable(QDir::cleanPath(dir)));

    // Replaces the files of Vite with those for TreeFrog
    const QList<QPair<QString, QString>> files = {
        {"frontend/main.js", "src/main.js"},
        {"frontend/vite.config.js", "vite.config.js"},
    };
    for (auto &file : files) {
        QFile::remove(dir + file.second);
        copy(dataDirPath + file.first, dir + file.second);
        if (!QFile::exists(dir + file.second)) {
            qCritical("Failed to create %s", qUtf8Printable(dir + file.second));
            return false;
        }
    }

    // Installs the packages. The application is complete without them, so a
    // failure is only a warning.
    std::printf("\nInstalling the packages by `yarn` ...\n");
    std::fflush(stdout);

    proc.setWorkingDirectory(dir);
    proc.start(QStandardPaths::findExecutable("yarn"), {"install"});
    const bool installed = proc.waitForFinished(INSTALL_TIMEOUT_MSEC);
    if (!installed) {
        proc.kill();
        proc.waitForFinished();
    }
    if (!installed || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        std::printf("%s\n", proc.readAll().constData());
        std::fflush(stdout);
        qWarning("Failed to install the packages%s", installed ? "." : ": timed out.");
        qWarning("Check the network connection and run `yarn` in the directory '%s'.", qUtf8Printable(QDir::cleanPath(dir)));
        return true;
    }
    std::printf("  created   %s\n", qUtf8Printable(QDir::cleanPath(dir + "node_modules")));
    return true;
}


bool createNewApplication(const QString &name, const QByteArray &templateSystem)
{
    if (name.isEmpty()) {
        qCritical("invalid argument");
        return false;
    }

    QDir dir(".");
    if (dir.exists(name)) {
        qCritical("directory already exists");
        return false;
    }

    const bool needsFrontend = (templateSystemMap.value(templateSystem) == TemplateSystem::Vite_Vue);
    if (needsFrontend && !isYarnAvailable()) {
        qCritical("Yarn is not available. The template 'vite+vue' requires Node.js and Yarn.");
        qCritical("Install Node.js (https://nodejs.org/), install Yarn by `npm install -g yarn`, and try again.");
        return false;
    }

    if (!dir.mkdir(name)) {
        qCritical("failed to create a directory %s", qUtf8Printable(name));
        return false;
    }
    std::printf("  created   %s\n", qUtf8Printable(name));

    // Creates sub-directories
    for (const QString &str : subDirs) {
        QString d = name + "/" + str;
        if (!mkpath(dir, d)) {
            return false;
        }
    }

    // Copies files
    copy(dataDirPath + "app.pro", name + "/" + name + ".pro");
    copy(dataDirPath + "app.agents.md", name + "/AGENTS.md");  // Guide for AI coding agents

    for (auto &path : filePaths) {
        QString filename = QFileInfo(path).fileName();
        QString dst = name + "/" + path;

        if (filename == "CMakeLists.txt") {
            copy(dataDirPath + path, dst);
        } else {
            copy(dataDirPath + filename, dst);
        }

        // Replaces a string in application.ini file
        if (filename == "application.ini") {
            replaceString(dst, "$SessionSecret$", randomString(30));
        }

        // Replaces a string in development.ini file
        if (filename == "development.ini") {
            replaceString(dst, "$TemplateSystem$", templateSystem);
        }
    }

#ifdef Q_OS_WIN
    // Add dummy model files
    ProjectFileGenerator progen(name + "/" + D_MODELS + "models.pro");
    QStringList dummy = {"objects/_dummymodel.h", "objects/_dummymodel.cpp"};
    progen.add(dummy);
#endif

    return needsFrontend ? createFrontend(name) : true;
}


int deleteScaffold(const QString &name)
{
    // Removes files
    QString str = name;
    str = str.remove('_').toLower().trimmed();

    if (QFileInfo(D_HELPERS + str + ".h").exists()) {
        QStringList helpers;
        helpers << str + ".h"
                << str + ".cpp";

        rmfiles(helpers, D_HELPERS, "helpers.pro");

    } else if (str.endsWith("validator", Qt::CaseInsensitive)) {
        QStringList helpers;
        helpers << str + ".h"
                << str + ".cpp";

        rmfiles(helpers, D_HELPERS, "helpers.pro");

    } else {
        QStringList ctrls, models, views;
        ctrls << str + "controller.h"
              << str + "controller.cpp"
              << "api" + str + "controller.h"
              << "api" + str + "controller.cpp";

        models << QLatin1String("sqlobjects/") + str + "object.h"
               << QLatin1String("mongoobjects/") + str + "object.h"
               << QLatin1String("objects/") + str + ".h"
               << QLatin1String("objects/") + str + ".cpp"
               << str + "service.h"
               << str + "service.cpp"
               << "api" + str + "service.h"
               << "api" + str + "service.cpp";

        // Template system
        if (templateSystem == TemplateSystem::Otama) {
            views << str + "/index.html"
                  << str + "/index.otm"
                  << str + "/show.html"
                  << str + "/show.otm"
                  << str + "/create.html"
                  << str + "/create.otm"
                  << str + "/save.html"
                  << str + "/save.otm";
        } else if (templateSystem == TemplateSystem::Erb || templateSystem == TemplateSystem::Vue
            || templateSystem == TemplateSystem::Vite_Vue) {
            views << str + "/index.erb"
                  << str + "/show.erb"
                  << str + "/create.erb"
                  << str + "/save.erb";
        } else {
            qCritical("Invalid template system specified");
            return 2;
        }

        bool allRemove = false;
        bool quit = false;

        // Removes controllers
        const QStringList removedCtrls = rmfiles(ctrls, allRemove, quit, D_CTRLS, "controllers.pro");
        if (removedCtrls.contains("api" + str + "controller.cpp")) {
            ApiControllerGenerator::removeRoutes(str);
        }
        if (quit) {
            std::exit(1);
            return 1;
        }

        // Removes models
        rmfiles(models, allRemove, quit, D_MODELS, "models.pro");
        if (quit) {
            std::exit(1);
            return 1;
        }

        // Removes views
        QStringList rmd = rmfiles(views, allRemove, quit, D_VIEWS);
        if (!rmd.isEmpty()) {
            QString path = D_VIEWS + "_src/" + str;
            QFile::remove(path + "_indexView.cpp");
            QFile::remove(path + "_showView.cpp");
            QFile::remove(path + "_entryView.cpp");
            QFile::remove(path + "_editView.cpp");
        }

        // Removes the sub-directory
        rmpath(D_VIEWS + str);

        // Removes the Vue components and the type; their names have the case of the model name
        if (!quit && templateSystem == TemplateSystem::Vite_Vue) {
            const QString frontendDir = "frontend/src/";
            const QStringList components = {str + "index.vue", str + "show.vue", str + "create.vue", str + "save.vue"};
            QStringList files;

            for (auto &file : QDir(frontendDir + "components").entryList(QDir::Files)) {
                if (components.contains(file, Qt::CaseInsensitive)) {
                    files << "components/" + file;
                }
            }
            for (auto &file : QDir(frontendDir + "types").entryList(QDir::Files)) {
                if (!file.compare(str + ".ts", Qt::CaseInsensitive)) {
                    files << "types/" + file;
                }
            }
            rmfiles(files, allRemove, quit, frontendDir);
        }
    }
    return 0;
}


bool checkIniFile()
{
    // Checking INI file
    if (!QFile::exists(appIni)) {
        qCritical("INI file not found, %s", qUtf8Printable(appIni));
        qCritical("Execute %s command in application root directory!", qUtf8Printable(QCoreApplication::arguments().value(0)));
        return false;
    }
    return true;
}


void printSuccessMessage(const QString &model)
{
    QString msg;

    if (!QFile("Makefile").exists() && !QFile("build/Makefile").exists()) {
        msg = "qmake:\n Run `qmake -r%0 CONFIG+=debug` to generate Makefile for debug mode.\n Run `qmake -r%0 CONFIG+=release` to generate Makefile for release mode.\n";
#ifdef Q_OS_DARWIN
        msg = msg.arg(" -spec macx-clang");
#else
        msg = msg.arg("");
#endif
        msg += "\n or\n\ncmake:\n";
        msg += " Run `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug` to generate Makefile for debug mode.\n";
        msg += " Run `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` to generate Makefile for release mode.\n";
        msg += " Run `cmake --build build --target cmake` to regenerate Makefile.";
    }

    if (templateSystem == TemplateSystem::Vite_Vue) {
        // The pages are blank unless Vite serves or has built the JavaScript
        msg += msg.isEmpty() ? "" : "\n\n";
        msg += "Vite: (in the directory 'frontend')\n";
        if (!QFile::exists("frontend/node_modules")) {
            msg += " Run `yarn` once to install the packages.\n";
        }
#ifdef Q_OS_WIN
        msg += " Run `yarn dev` and keep it running while using `treefrog -e dev`.\n";
#else
        msg += " Run `yarn dev` and keep it running while using `treefrog -e dev -r`.\n";
#endif
        msg += " Run `yarn build` for the release version, before starting the server.";
    }

    putchar('\n');
    int port = appSettings.value("ListenPort").toInt();
    if (port > 0 && port <= USHRT_MAX)
        std::printf(" Index page URL:  http://localhost:%d/%s/index\n\n", port, qUtf8Printable(model));

    if (!msg.isEmpty()) {
        puts(qUtf8Printable(msg));
    }
}


std::unique_ptr<Generator> createServiceGenerator(TemplateSystem templateSystem, const QString &service, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int lockRevIdx)
{
    if (templateSystem == TemplateSystem::Erb) {
        return std::make_unique<ServiceGenerator>(service, fields, pkIdx, lockRevIdx);
    } else if (templateSystem == TemplateSystem::Vue) {
        return std::make_unique<VueServiceGenerator>(service, fields, pkIdx, lockRevIdx);
    } else if (templateSystem == TemplateSystem::Vite_Vue) {
        return std::make_unique<ViteVueServiceGenerator>(service, fields, pkIdx, lockRevIdx);
    } else if (templateSystem == TemplateSystem::Otama) {
        return std::make_unique<ServiceGenerator>(service, fields, pkIdx, lockRevIdx);
    } else {
        qCritical("Invalid template system specified");
        return nullptr;
    }
}


std::unique_ptr<Generator> createViewGenerator(TemplateSystem templateSystem, const QString &view, const QList<QPair<QString, QMetaType::Type>> &fields, int pkIdx, int autoValIdx)
{
    if (templateSystem == TemplateSystem::Erb) {
        return std::make_unique<ErbGenerator>(view, fields, pkIdx, autoValIdx);
    } else if (templateSystem == TemplateSystem::Vue) {
        warnVueDeprecated();
        return std::make_unique<VueErbGenerator>(view, fields, pkIdx, autoValIdx);
    } else if (templateSystem == TemplateSystem::Vite_Vue) {
        return std::make_unique<ViteVueGenerator>(view, fields, pkIdx, autoValIdx);
    } else if (templateSystem == TemplateSystem::Otama) {
        return std::make_unique<OtamaGenerator>(view, fields, pkIdx, autoValIdx);
    } else {
        qCritical("Invalid template system specified");
        return nullptr;
    }
}


// Updates the TypeScript type of the model if the scaffold has created it
void updateFrontendJsType(const ModelGenerator &modelgen)
{
    const QString path = "frontend/src/types/" + modelgen.model() + ".ts";

    if (templateSystem == TemplateSystem::Vite_Vue && QFile::exists(path)) {
        ViteVueGenerator viewgen(modelgen.model(), modelgen.fieldList(), modelgen.primaryKeyIndex(), modelgen.autoValueIndex());
        if (viewgen.generateJsType(path)) {
            std::printf("\nIf the columns of the table have changed, edit the components in\n"
                        "frontend/src/components according to %s.\n", qUtf8Printable(path));
        }
    }
}

}


int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QStringList args = QCoreApplication::arguments();
    SubCommand subcmd = subCommands.value(args.value(1), SubCommand::Invalid);

    switch (subcmd) {
    case SubCommand::Invalid:
        qCritical("invalid argument");
        return 1;
        break;

    case SubCommand::Help:
        usage();
        break;

    case SubCommand::New: {
        // Creates new project
        QByteArray ts = "erb";
        if (args.count() > 4 && args.value(3) == "--template") {
            const auto name = args.value(4).toLower();
            if (templateSystemMap.contains(name)) {
                ts = name.toLatin1();
            }
        }

        if (!createNewApplication(args.value(2), ts)) {
            return 1;
        }

        if (templateSystemMap.value(ts) == TemplateSystem::Vue) {
            warnVueDeprecated();
        }
        break;
    }

    case SubCommand::ShowDrivers:
        std::printf("Available database drivers for Qt:\n");
        for (QStringListIterator i(TableSchema::databaseDrivers()); i.hasNext();) {
            std::printf("  %s\n", qUtf8Printable(i.next()));
        }
        break;

    case SubCommand::ShowDriverPath: {
        QString path = QLibraryInfo::path(QLibraryInfo::PluginsPath) + "/sqldrivers";
        QFileInfo fi(path);
        if (!fi.exists() || !fi.isDir()) {
            qCritical("Error: database driver's directory not found");
            return 1;
        }
        std::printf("%s\n", qUtf8Printable(fi.canonicalFilePath()));
        break;
    }

    case SubCommand::ShowTables:
        if (checkIniFile()) {
            QStringList tables = TableSchema::tables();
            if (!tables.isEmpty()) {
                std::printf("-----------------\nAvailable tables:\n");
                for (QStringListIterator i(tables); i.hasNext();) {
                    std::printf("  %s\n", qUtf8Printable(i.next()));
                }
                putchar('\n');
            }
        } else {
            return 2;
        }
        break;

    case SubCommand::ShowCollections:
        if (checkIniFile()) {
            // MongoDB settings
            QString mongoini = appSettings.value("MongoDbSettingsFile").toString().trimmed();
            QString mnginipath = QLatin1String("config/") + mongoini;

            if (mongoini.isEmpty() || !QFile(mnginipath).exists()) {
                qCritical("MongoDB settings file not found");
                return 2;
            }

            MongoCommand mongo(mnginipath);
            if (!mongo.open("dev")) {
                return 2;
            }

            QStringList colls = mongo.getCollectionNames();
            std::printf("-----------------\nExisting collections:\n");
            for (auto &col : colls) {
                std::printf("  %s\n", qUtf8Printable(col));
            }
            putchar('\n');
        }
        break;

    default: {
        if (argc < 3) {
            qCritical("invalid argument");
            return 1;
        }

        if (!checkIniFile()) {
            return 2;
        }

        // Template system
        QString ts = devSettings.value("TemplateSystem").toString().toLower();
        if (ts.isEmpty()) {
            ts = appSettings.value("TemplateSystem", "Erb").toString().toLower();
        }

        if (!templateSystemMap.contains(ts)) {
            qCritical("Invalid template system specified: %s", qUtf8Printable(ts));
            return 2;
        } else {
           templateSystem = templateSystemMap.value(ts);
        }

        switch (subcmd) {
        case SubCommand::Controller: {
            QString ctrl = args.value(2);
            ControllerGenerator crtlgen(ctrl, args.mid(3));
            crtlgen.generate(D_CTRLS);

            // Create view directory
            QDir dir(D_VIEWS + ((ctrl.contains('_')) ? ctrl.toLower() : fieldNameToVariableName(ctrl).toLower()));
            mkpath(dir, ".");
            copy(dataDirPath + ".trim_mode", dir);
            break;
        }

        case SubCommand::Model: {
            ModelGenerator modelgen(ModelGenerator::Sql, args.value(3), args.value(2));
            modelgen.generate(D_MODELS);

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            // Generates servie file of the specified template system
            std::unique_ptr<Generator> svrgen = createServiceGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            if (svrgen) {
                svrgen->generate(D_MODELS);
            }
            updateFrontendJsType(modelgen);
            break;
        }

        case SubCommand::Helper: {
            HelperGenerator helpergen(args.value(2));
            helpergen.generate(D_HELPERS);
            break;
        }

        case SubCommand::UserModel: {
            ModelGenerator modelgen(ModelGenerator::Sql, args.value(5), args.value(2), args.mid(3, 2));
            modelgen.generate(D_MODELS, true);

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            // Generates servie file of the specified template system
            std::unique_ptr<Generator> svrgen = createServiceGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            if (svrgen) {
                svrgen->generate(D_MODELS);
            }
            updateFrontendJsType(modelgen);
            break;
        }

        case SubCommand::SqlObject: {
            SqlObjGenerator sqlgen(args.value(3), args.value(2));
            QString path = sqlgen.generate(D_MODELS);

            // Generates a project file
            ProjectFileGenerator progen(D_MODELS + "models.pro");
            progen.add(QStringList(path));
            break;
        }

        case SubCommand::MongoScaffold: {
            ModelGenerator modelgen(ModelGenerator::Mongo, args.value(2));
            bool success = modelgen.generate(D_MODELS);

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            // Generates view files of the specified template system
            std::unique_ptr<Generator> svrgen = createServiceGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            if (svrgen) {
                svrgen->generate(D_MODELS);
            } else {
                qCritical("Invalid template system specified");
                return 2;
            }

            ControllerGenerator crtlgen(modelgen.model(), modelgen.fieldList(), modelgen.primaryKeyIndex(), modelgen.lockRevisionIndex());
            success &= crtlgen.generate(D_CTRLS);

            // Generates view files of the specified template system
            std::unique_ptr<Generator> viewgen = createViewGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), modelgen.primaryKeyIndex(), modelgen.autoValueIndex());
            if (viewgen) {
                viewgen->generate(D_VIEWS);
            } else {
                return 2;
            }

            if (success) {
                printSuccessMessage(modelgen.model());
            }
            break;
        }

        case SubCommand::MongoModel: {
            ModelGenerator modelgen(ModelGenerator::Mongo, args.value(2));
            modelgen.generate(D_MODELS);

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            // Generates servie file of the specified template system
            std::unique_ptr<Generator> svrgen = createServiceGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            if (svrgen) {
                svrgen->generate(D_MODELS);
            }
            updateFrontendJsType(modelgen);
            break;
        }

        case SubCommand::WebSocketEndpoint: {
            const QString appendpointfiles[] = {"controllers/applicationendpoint.h",
                "controllers/applicationendpoint.cpp"};

            ProjectFileGenerator progen(D_CTRLS + "controllers.pro");

            for (auto &dst : appendpointfiles) {
                if (!QFile::exists(dst)) {
                    QString filename = QFileInfo(dst).fileName();
                    copy(dataDirPath + filename, dst);
                    progen.add(QStringList(filename));
                }
            }

            WebSocketGenerator wsgen(args.value(2));
            wsgen.generate(D_CTRLS);
            break;
        }

        case SubCommand::Api: {
            ModelGenerator modelgen(ModelGenerator::Sql, args.value(3), args.value(2));
            modelgen.generate(D_MODELS);

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            ApiServiceGenerator srvgen(modelgen.model(), modelgen.fieldList(), pkidx, modelgen.autoValueIndex(), modelgen.lockRevisionIndex());
            srvgen.generate(D_MODELS);

            ApiControllerGenerator apigen(modelgen.model(), modelgen.fieldList(), pkidx);
            apigen.generate(D_CTRLS);
            apigen.addRoutes();
            break;
        }

        case SubCommand::Validator: {
            ValidatorGenerator validgen(args.value(2));
            validgen.generate(D_HELPERS);
            break;
        }

        case SubCommand::Mailer: {
            MailerGenerator mailgen(args.value(2), args.mid(3));
            mailgen.generate(D_CTRLS);
            copy(dataDirPath + "mail.erb", D_VIEWS + "mailer/mail.erb");
            break;
        }

        case SubCommand::Scaffold: {
            ModelGenerator modelgen(ModelGenerator::Sql, args.value(3), args.value(2));
            bool success = modelgen.generate(D_MODELS);

            if (!success) {
                return 2;
            }

            int pkidx = modelgen.primaryKeyIndex();
            if (pkidx < 0) {
                qWarning("Primary key not found. [table name: %s]", qUtf8Printable(args.value(2)));
                return 2;
            }

            ControllerGenerator crtlgen(modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            success &= crtlgen.generate(D_CTRLS);

            // Generates service file of the specified template system
            std::unique_ptr<Generator> svrgen = createServiceGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), pkidx, modelgen.lockRevisionIndex());
            if (svrgen) {
                svrgen->generate(D_MODELS);
            } else {
                qCritical("Invalid template system specified");
                return 2;
            }

            // Generates view files of the specified template system
            std::unique_ptr<Generator> viewgen = createViewGenerator(templateSystem, modelgen.model(), modelgen.fieldList(), modelgen.primaryKeyIndex(), modelgen.autoValueIndex());
            if (viewgen) {
                viewgen->generate(D_VIEWS);
            } else {
                qCritical("Invalid template system specified");
                return 2;
            }

            if (success) {
                printSuccessMessage(modelgen.model());
            }
            break;
        }

        case SubCommand::Delete: {
            // Removes files
            int ret = deleteScaffold(args.value(2));
            if (ret) {
                return ret;
            }
            break;
        }

        default:
            qCritical("internal error");
            return 1;
        }
        break;
    }
    }
    return 0;
}
