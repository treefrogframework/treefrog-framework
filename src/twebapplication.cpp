/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tcachefactory.h"
#include "tdatabasecontextmainthread.h"
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QReadLocker>
#include <QWriteLocker>
#include <TAppSettings>
#include <TSystemGlobal>
#include <TCache>
#include <TJobScheduler>
#include <TWebApplication>
#include <cstdlib>
#include <thread>  // for hardware_concurrency()

constexpr auto DEFAULT_INTERNET_MEDIA_TYPE = "text/plain";
constexpr auto DEFAULT_DATABASE_ENVIRONMENT = "product";
static const QMap<QString, TWebApplication::MultiProcessingModule> availableModules {
    {"thread", TWebApplication::MultiProcessingModule::Thread},
    {"epoll",  TWebApplication::MultiProcessingModule::Epoll},
    {"uring",  TWebApplication::MultiProcessingModule::Uring},
};
using enum TWebApplication::MultiProcessingModule;

/*!
  \class TWebApplication
  \brief The TWebApplication class provides an event loop and the settings of
  TreeFrog applications.

  The unique object is obtained by Tf::app().

  \code
  QString path = Tf::app()->publicPath() + "images/logo.png";
  QVariant limit = Tf::app()->getConfigValue("myapp", "Limit", 100);  // config/myapp.ini
  \endcode
  \sa Tf::app(), Tf::conf(), TAppSettings
*/

/*!
  Constructor. Reads the settings files in the config directory of the web root
  directory given as a command-line argument. The option '-e' specifies the
  database environment.
*/
TWebApplication::TWebApplication(int &argc, char **argv) :
#ifdef TF_USE_GUI_MODULE
    QApplication(argc, argv),
#else
    QCoreApplication(argc, argv),
#endif
    _dbEnvironment(DEFAULT_DATABASE_ENVIRONMENT)
{
#if defined(Q_OS_WIN)
    installNativeEventFilter(new TNativeEventFilter);
#endif

    // parse command-line args
    _webRootAbsolutePath = ".";
    QStringList args = arguments();
    args.removeFirst();
    for (QStringListIterator i(args); i.hasNext();) {
        const QString &arg = i.next();
        if (arg.startsWith('-')) {
            if (arg == "-e" && i.hasNext()) {
                _dbEnvironment = i.next();
            }
            if (arg == "-i" && i.hasNext()) {
                _appServerId = i.next().toInt();
            }
        } else {
            if (QDir(arg).exists()) {
                _webRootAbsolutePath = arg;
                if (!_webRootAbsolutePath.endsWith("/")) {
                    _webRootAbsolutePath += "/";
                }
            }
        }
    }

    QDir webRoot(_webRootAbsolutePath);
    if (webRoot.exists()) {
        _webRootAbsolutePath = webRoot.absolutePath() + "/";
    }

    // Sets application name
    QString appName = QDir(_webRootAbsolutePath).dirName();
    if (!appName.isEmpty()) {
        setApplicationName(appName);
    }

    // Creates settings objects
    TAppSettings::instantiate(appSettingsFilePath());
    QSettings loggerSetting(configPath() + "logger.ini", QSettings::IniFormat, this);
    QSettings validationSetting(configPath() + "validation.ini", QSettings::IniFormat, this);
    // Internet media types
    QSettings *mediaTypes;
    if (QFileInfo(configPath() + "internet_media_types.ini").exists()) {
        mediaTypes = new QSettings(configPath() + "internet_media_types.ini", QSettings::IniFormat, this);
    } else {
        mediaTypes = new QSettings(configPath() + "initializers/internet_media_types.ini", QSettings::IniFormat, this);
    }
    // Gets codecs
    auto enc = QStringConverter::encodingForName(Tf::appSettings()->value(Tf::InternalEncoding).toByteArray().trimmed().data());
    if (enc) {
        _encodingInternal = enc.value();
    }

    enc = QStringConverter::encodingForName(Tf::appSettings()->value(Tf::HttpOutputEncoding).toByteArray().trimmed().data());
    if (enc) {
        _encodingHttp = enc.value();
    }

    // Sets codecs for INI files
    _loggerSetting = Tf::settingsToMap(loggerSetting);
    _validationSetting = Tf::settingsToMap(validationSetting);
    _mediaTypes = Tf::settingsToMap(*mediaTypes);
    delete mediaTypes;

    loadDatabaseSettings();
}


/*!
  Destructor.
*/
TWebApplication::~TWebApplication()
{
}

/*!
  Loads the settings of the SQL databases, the KVS and the cache for the current
  database environment. Internal use only.
*/
void TWebApplication::loadDatabaseSettings()
{
    _sqlSettings.clear();
    _kvsSettings.fill(QVariantMap());
    _cacheSqlDbIndex = -1;

    // SQL DB settings
    const QStringList files = []() {
        // delimiter: comma or space
        QStringList files;
        QStringList dbsets = Tf::appSettings()->value(Tf::SqlDatabaseSettingsFiles).toStringList();
        if (dbsets.isEmpty()) {
            dbsets = Tf::appSettings()->readValue("DatabaseSettingsFiles").toStringList();
        }
        for (auto &s : dbsets) {
            files << s.simplified().split(QLatin1Char(' '));
        }
        return files;
    }();

    for (auto &f : files) {
        QSettings settings(configPath() + f, QSettings::IniFormat);
        _sqlSettings.append(Tf::settingsToMap(settings, _dbEnvironment));
    }

    // MongoDB settings
    QString mongoini = Tf::appSettings()->value(Tf::MongoDbSettingsFile).toString().trimmed();
    if (!mongoini.isEmpty()) {
        QString mnginipath = configPath() + mongoini;
        if (QFile(mnginipath).exists()) {
            QSettings settings(mnginipath, QSettings::IniFormat);
            _kvsSettings[(int)Tf::KvsEngine::MongoDB] = Tf::settingsToMap(settings, _dbEnvironment);
        }
    }

    // Redis settings
    QString redisini = Tf::appSettings()->value(Tf::RedisSettingsFile).toString().trimmed();
    if (!redisini.isEmpty()) {
        QString redisinipath = configPath() + redisini;
        if (QFile(redisinipath).exists()) {
            QSettings settings(redisinipath, QSettings::IniFormat);
            _kvsSettings[(int)Tf::KvsEngine::Redis] = Tf::settingsToMap(settings, _dbEnvironment);
        }
    }

    // Memcached settings
    QString memcachedini = Tf::appSettings()->value(Tf::MemcachedSettingsFile).toString().trimmed();
    if (!memcachedini.isEmpty()) {
        QString memcachedinipath = configPath() + memcachedini;
        if (QFile(memcachedinipath).exists()) {
            QSettings settings(memcachedinipath, QSettings::IniFormat);
            _kvsSettings[(int)Tf::KvsEngine::Memcached] = Tf::settingsToMap(settings, _dbEnvironment);
        }
    }

    // SharedMemory settings (dummy data)
    _kvsSettings[(int)Tf::KvsEngine::SharedMemory] = QMap<QString, QVariant> {
        {"DatabaseName", "tfcache.shm"},
        {"ConnectOptions", "MEMORY_SIZE=1G"},
    };

    // Cache settings
    if (cacheEnabled()) {
        auto backend = cacheBackend();
        QString path = Tf::appSettings()->value(Tf::CacheSettingsFile).toString().trimmed();
        if (!path.isEmpty()) {
            QVariantMap settings = TCacheFactory::defaultSettings(backend);
            // Copy settings
            QSettings iniset(configPath() + path, QSettings::IniFormat);
            iniset.beginGroup(backend);
            for (auto &k : iniset.allKeys()) {
                auto val = iniset.value(k).toString().trimmed();
                if (!val.isEmpty()) {
                    settings.insert(k, iniset.value(k));
                }
            }

            if (TCacheFactory::dbType(backend) == TCacheStore::SQL) {
                _sqlSettings.append(settings);
                _cacheSqlDbIndex = _sqlSettings.count() - 1;
            } else if (TCacheFactory::dbType(backend) == TCacheStore::KVS) {
                _kvsSettings[(int)Tf::KvsEngine::CacheKvs] = settings;
            }
        }
    }
}

/*!
  Enters the main event loop and waits until exit() is called. Returns the
  value that was set to exit() (which is 0 if exit() is called via quit()).
*/
int TWebApplication::exec()
{
    resetSignalNumber();

#ifdef TF_USE_GUI_MODULE
    int ret = QApplication::exec();
#else
    int ret = QCoreApplication::exec();
#endif

    QEventLoop eventLoop;
    while (eventLoop.processEvents()) {
    }
    return ret;
}

/*!
  Returns true if the web root directory exists; otherwise returns false.
*/
bool TWebApplication::webRootExists() const
{
    return !_webRootAbsolutePath.isEmpty() && QDir(_webRootAbsolutePath).exists();
}

/*!
  Returns the absolute path of the public directory, with a trailing slash.
*/
QString TWebApplication::publicPath() const
{
    return webRootPath() + "public/";
}

/*!
  Returns the absolute path of the config directory, with a trailing slash.
*/
QString TWebApplication::configPath() const
{
    return webRootPath() + "config/";
}

/*!
  Returns the absolute path of the library directory, with a trailing slash.
*/
QString TWebApplication::libPath() const
{
    return webRootPath() + "lib/";
}

/*!
  Returns the absolute path of the log directory, with a trailing slash.
*/
QString TWebApplication::logPath() const
{
    return webRootPath() + "log/";
}

/*!
  Returns the absolute path of the plugin directory, with a trailing slash.
*/
QString TWebApplication::pluginPath() const
{
    return webRootPath() + "plugin/";
}

/*!
  Returns the absolute path of the tmp directory, with a trailing slash.
*/
QString TWebApplication::tmpPath() const
{
    return webRootPath() + "tmp/";
}

/*!
  Returns true if the file of the application settings exists and contains one or
  more settings; otherwise returns false.
*/
bool TWebApplication::appSettingsFileExists() const
{
    return !Tf::appSettings()->_appIniSettings->allKeys().isEmpty();
}

/*!
  Returns the absolute file path of the application settings, the
  application.ini.
  \sa Tf::appSettings()
*/
QString TWebApplication::appSettingsFilePath() const
{
    return configPath() + "application.ini";
}

/*!
  Returns a reference to the map of the settings of the SQL database
  \a databaseId for the current database environment. If there is no such
  database, returns an empty map.
  \sa databaseEnvironment()
*/
const QVariantMap &TWebApplication::sqlDatabaseSettings(int databaseId) const
{
    static QVariantMap invalidSettings;
    return (databaseId >= 0 && databaseId < _sqlSettings.count()) ? _sqlSettings[databaseId] : invalidSettings;
}

/*!
  Returns the number of SQL databases, i.e.\ the number of the files set by the
  setting \a SqlDatabaseSettingsFiles in the application.ini, plus one if an SQL
  database is used for the cache. The database IDs are from 0 to this number
  minus 1.
*/
int TWebApplication::sqlDatabaseSettingsCount() const
{
    return _sqlSettings.count();
}

/*!
  Returns the ID of the SQL database used for the cache. If the backend of the
  cache isn't an SQL database, returns -1.
*/
int TWebApplication::databaseIdForCache() const
{
    return _cacheSqlDbIndex;
}

/*!
  Returns a reference to the map of the settings of the \a engine for the current
  database environment.
  \sa isKvsAvailable()
*/
const QVariantMap &TWebApplication::kvsSettings(Tf::KvsEngine engine) const
{
    return _kvsSettings[(int)engine];
}

/*!
  Returns true if the settings of the \a engine exist; otherwise returns false.
  This function doesn't check the connection to the server.
*/
bool TWebApplication::isKvsAvailable(Tf::KvsEngine engine) const
{
    return !_kvsSettings[(int)engine].isEmpty();
}


/*!
  Returns the internet media type associated with the file extension
  \a ext, which is defined in the internet_media_types.ini. If it isn't defined,
  returns "text/plain". If \a appendCharset is true, the character set of the
  HTTP output is appended to the types of text.
*/
QByteArray TWebApplication::internetMediaType(const QString &ext, bool appendCharset)
{
    if (ext.isEmpty()) {
        return QByteArray();
    }

    QString type = _mediaTypes.value(ext.toLower(), DEFAULT_INTERNET_MEDIA_TYPE).toString();
    if (appendCharset && type.startsWith("text", Qt::CaseInsensitive)) {
        type += "; charset=" + QLatin1String(QStringConverter::nameForEncoding(Tf::app()->encodingForHttpOutput()));
    }
    return type.toLatin1();
}

/*!
  Returns the error message for validation of the given \a rule. These messages
  are defined in the validation.ini.
  \sa Tf::ValidationRule, TFormValidator
*/
QString TWebApplication::validationErrorMessage(int rule) const
{
    return _validationSetting.value("ErrorMessage/" + QString::number(rule)).toString();
}

// Returns the name of the module in the application.ini, i.e. thread, epoll or uring.
// Returns 'thread' if it is unknown or not supported.
static QString readMultiProcessingModuleString()
{
    static const QString module = []() {
        QString mpm = Tf::appSettings()->value(Tf::MultiProcessingModule).toString().trimmed().toLower();

        QStringList modules = availableModules.keys();
        if (!modules.contains(mpm)) {
            tSystemWarn("Unsupported MPM: {}. Uses thread instead.", mpm);
            Tf::warn("Unsupported MPM: {}. Uses thread instead.", mpm);
            return QString("thread");
        }

        if (mpm == "epoll") {
#ifdef Q_OS_LINUX
            tSystemWarn("MPM epoll is deprecated. Use thread or uring instead.");
            Tf::warn("MPM epoll is deprecated. Use thread or uring instead.");
#else
            tSystemWarn("Unsupported MPM: epoll (Linux only). Uses thread instead.");
            Tf::warn("Unsupported MPM: epoll (Linux only). Uses thread instead.");
            return QString("thread");
#endif
        } else if (mpm == "uring") {
#ifndef Q_OS_LINUX
            tSystemWarn("Unsupported MPM: uring (Linux only). Uses thread instead.");
            Tf::warn("Unsupported MPM: uring (Linux only). Uses thread instead.");
            return QString("thread");
#endif
        }
        return mpm;
    }();
    return module;
}

/*!
  Returns the name of the multi-processing module in use, i.e.\ thread, epoll or
  uring, which is a part of the keys of its settings, such as
  \a MPM.thread.MaxAppServers. It can differ from the setting in the
  application.ini.
  \sa multiProcessingModule()
*/
QString TWebApplication::multiProcessingModuleString() const
{
    return availableModules.key(Tf::app()->multiProcessingModule());
}

/*!
  Returns the multi-processing module that is set by the setting
  \a MultiProcessingModule in the application.ini, i.e.\ thread, epoll or uring.
  Since epoll and uring are supported only on Linux, Thread is returned for them
  on other platforms, and also for an unknown value. In these cases the settings
  of \a MPM.thread are used. The module epoll is deprecated; use thread or uring.
*/
TWebApplication::MultiProcessingModule TWebApplication::multiProcessingModule() const
{
    static TWebApplication::MultiProcessingModule module = []() {
        QString mpm = readMultiProcessingModuleString();
        tSystemDebug("Multi-Processing Module: {}", qUtf8Printable(mpm));
        return availableModules.value(mpm, MultiProcessingModule::Thread);
    }();

    return (_multiProcessingModule == MultiProcessingModule::Invalid) ? module : _multiProcessingModule;
}

/*!
  Sets the multi-processing module to \a mpm, which takes precedence over the
  setting in the application.ini. Call this function before starting threads,
  because it isn't thread-safe. Internal use only.
*/
void TWebApplication::setMultiProcessingModule(MultiProcessingModule mpm)
{
    if (_multiProcessingModule == MultiProcessingModule::Invalid) {
        _multiProcessingModule = multiProcessingModule();  // application.ini
    }

    if (mpm != MultiProcessingModule::Invalid) {
        _multiProcessingModule = mpm;
    }
}

/*!
  Returns the maximum number of application server processes, which is set by the
  setting of the current module in the application.ini, such as
  \a MPM.thread.MaxAppServers. If it is 0 or less, returns the number of the CPU
  cores.
*/
int TWebApplication::maxNumberOfAppServers() const
{
    static const int maxServers = ([&]() -> int {
        int num = Tf::appSettings()->readValue(QLatin1String("MPM.") + multiProcessingModuleString() + ".MaxAppServers").toInt();

        if (num <= 0) {
            num = qMax(std::thread::hardware_concurrency(), (uint)1);
            tSystemWarn("Sets max number of AP servers to {}", num);
        }
        return num;
    }());
    return maxServers;
}

/*!
  Returns the maximum number of threads per application server process that
  execute actions simultaneously. For the modules thread and uring, it is set by
  the setting in the application.ini, such as
  \a MPM.thread.MaxThreadsPerAppServer, and 16 if not set. For the module epoll,
  it is always 128.
*/
int TWebApplication::maxNumberOfThreadsPerAppServer() const
{
    static int maxNumber = [&]() {
        int maxNum = 0;

        switch (Tf::app()->multiProcessingModule()) {
        case MultiProcessingModule::Thread:
        case MultiProcessingModule::Uring:
            maxNum = Tf::appSettings()->readValue(QLatin1String("MPM.") + multiProcessingModuleString() + ".MaxThreadsPerAppServer").toInt();
            maxNum = (maxNum > 0) ? maxNum : 16;
            break;

        case MultiProcessingModule::Epoll:
            maxNum = 128;
            break;

        default:
            break;
        }
        tSystemDebug("MaxThreadsPerAppServer: {}", maxNum);
        return maxNum;
    }();

    return maxNumber;
}

/*!
  Returns the absolute file path of the routes config, the routes.cfg.
*/
QString TWebApplication::routesConfigFilePath() const
{
    return configPath() + "routes.cfg";
}

/*!
  Returns the absolute file path of the system log, which is set by the
  setting \a SystemLog.FilePath in the application.ini.
*/
QString TWebApplication::systemLogFilePath() const
{
    QFileInfo fi(Tf::appSettings()->value(Tf::SystemLogFilePath).toString());
    return (fi.isAbsolute()) ? fi.absoluteFilePath() : webRootPath() + fi.filePath();
}

/*!
  Returns the absolute file path of the access log, which is set by the
  setting \a AccessLog.FilePath in the application.ini. If it isn't set, returns
  an empty string.
*/
QString TWebApplication::accessLogFilePath() const
{
    QString name = Tf::appSettings()->value(Tf::AccessLogFilePath).toString().trimmed();
    if (name.isEmpty()) {
        return name;
    }

    QFileInfo fi(name);
    return (fi.isAbsolute()) ? fi.absoluteFilePath() : webRootPath() + fi.filePath();
}

/*!
  Returns the absolute file path of the SQL query log, which is set by the
  setting \a SqlQueryLog.FilePath in the application.ini. If it isn't set,
  returns an empty string.
*/
QString TWebApplication::sqlQueryLogFilePath() const
{
    QString path = Tf::appSettings()->value(Tf::SqlQueryLogFilePath).toString().trimmed();
    if (!path.isEmpty()) {
        QFileInfo fi(path);
        path = (fi.isAbsolute()) ? fi.absoluteFilePath() : webRootPath() + fi.filePath();
    }
    return path;
}


/*!
  Reimplemented from QObject::timerEvent().
*/
void TWebApplication::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == _timer.timerId()) {
        if (signalNumber() >= 0) {
            tSystemDebug("TWebApplication trapped signal  number:{}", signalNumber());
            //timer.stop();   /* Don't stop this timer */
            QCoreApplication::exit(signalNumber());
        }
    } else {
#ifdef TF_USE_GUI_MODULE
        QApplication::timerEvent(event);
#else
        QCoreApplication::timerEvent(event);
#endif
    }
}


static TDatabaseContextThread *databaseContextMain()
{
    static TDatabaseContextMainThread *databaseThread = []() {
        auto *thread = new TDatabaseContextMainThread;
        thread->start();
        return thread;
    }();
    return databaseThread;
}


/*!
  Returns the thread that has an event loop and a database context, in which
  background processes and delayed emails are processed.
  \sa TBackgroundProcess
*/
QThread *TWebApplication::databaseContextMainThread() const
{
    return databaseContextMain();
}


/*!
  Returns the database context of the thread databaseContextMainThread().
  Internal use only.
*/
TDatabaseContext *TWebApplication::mainDatabaseContext() const
{
    return databaseContextMain();
}


/*!
  Returns the settings of the file config/\a configName.ini or
  config/\a configName.json as a map. The content of the file is cached at the
  first time, so the application must be restarted to reflect changes to it. For
  an INI file, the key of an item in a section is "section/key". If the file
  doesn't exist, returns an empty map.

  This function is thread-safe. The reference is valid until the application
  exits, because the maps are never changed or removed.
  \sa getConfigValue(), Tf::conf()
*/
const QVariantMap &TWebApplication::getConfig(const QString &configName)
{
    static QReadWriteLock lock;
    const auto cnf = configName.toLower();

    {
        QReadLocker locker(&lock);
        auto it = _configMap.constFind(cnf);
        if (it != _configMap.constEnd()) {
            return it.value();
        }
    }

    QWriteLocker locker(&lock);
    // Another thread may have read the file while waiting for the lock
    if (!_configMap.contains(cnf)) {
        QDir dir(configPath());
        QStringList filters = {configName + ".*", configName};
        const auto filist = dir.entryInfoList(filters);

        if (filist.isEmpty()) {
            tSystemWarn("No such config, {}", configName);
        } else {
            for (auto &fi : filist) {
                auto suffix = fi.completeSuffix().toLower();
                if (suffix == "ini") {
                    // INI format
                    QVariantMap map;
                    QSettings settings(fi.absoluteFilePath(), QSettings::IniFormat);
                    for (auto &k : (const QStringList &)settings.allKeys()) {
                        map.insert(k, settings.value(k));
                    }
                    _configMap.insert(cnf, map);
                    break;

                } else if (suffix == "json") {
                    // JSON format
                    QFile jsonFile(fi.absoluteFilePath());
                    if (jsonFile.open(QIODevice::ReadOnly)) {
                        auto json = QJsonDocument::fromJson(jsonFile.readAll()).object();
                        jsonFile.close();
                        _configMap.insert(cnf, json.toVariantMap());
                        break;
                    }

                } else {
                    tSystemWarn("Invalid format config, {}", fi.fileName());
                }
            }
        }
    }
    return _configMap[cnf];  // Adds an empty map if the file wasn't read
}


/*!
  Returns the value of the \a key in the config file \a configName. If the
  \a key doesn't exist, returns \a defaultValue.
  \sa getConfig()
*/
QVariant TWebApplication::getConfigValue(const QString &configName, const QString &key, const QVariant &defaultValue)
{
    return getConfig(configName).value(key, defaultValue);
}


/*!
  Returns true if the cache is available, i.e.\ if the setting
  \a Cache.SettingsFile is set in the application.ini; otherwise returns false.
  \sa Tf::cache()
*/
bool TWebApplication::cacheEnabled() const
{
    static bool enable = !Tf::appSettings()->value(Tf::CacheSettingsFile).toString().trimmed().isEmpty();
    return enable;
}


/*!
  Returns the name of the backend of the cache in lowercase, which is set by the
  setting \a Cache.Backend in the application.ini.
*/
QString TWebApplication::cacheBackend() const
{
    static QString backend = Tf::appSettings()->value(Tf::CacheBackend).toString().toLower();
    return backend;
}


/*!
  Initializes the cache. Internal use only.
*/
void TWebApplication::initializeCache()
{
    class CacheInitializer : public TJobScheduler {
    protected:
        void job() override
        {
            Tf::cache()->initialize();
            tSystemInfo("Initialized cache");
        }
    };

    if (cacheEnabled() && _appServerId == 0) {
        // Initialize cache
        auto initializer = new CacheInitializer;
        initializer->setAutoDelete(true);
        initializer->setSingleShot(true);
        initializer->start(10);
    }
}


/*!
  Cleans up the cache. Internal use only.
*/
void TWebApplication::cleanupCache()
{
    class CacheCleaner : public TJobScheduler {
    protected:
        void job() override
        {
            Tf::cache()->cleanup();
            tSystemInfo("Cleanup cache");
        }
    };

    if (cacheEnabled()) {
        // Initialize cache
        auto cleaner = new CacheCleaner;
        cleaner->setAutoDelete(true);
        cleaner->setSingleShot(true);
        cleaner->start(1);
        cleaner->wait(1000);
    }
}

/*!
  \fn QString TWebApplication::webRootPath() const
  Returns the absolute path of the web root directory, with a trailing slash.
*/


/*!
  \fn const QVariantMap &TWebApplication::loggerSettings() const
  Returns a reference to the map of the settings of the logger, which are read
  from the logger.ini.
*/

/*!
  \fn const QVariantMap &TWebApplication::validationSettings() const
  Returns a reference to the map of the settings of the validation, which are
  read from the validation.ini.
*/

/*!
  \fn QStringConverter::Encoding TWebApplication::encodingForInternal() const
  Returns the encoding used internally, which is set by the setting
  \a InternalEncoding in the application.ini. Default is UTF-8.
*/

/*!
  \fn QStringConverter::Encoding TWebApplication::encodingForHttpOutput() const
  Returns the encoding of the HTTP output used by the action views, which is set
  by the setting \a HttpOutputEncoding in the application.ini. Default is UTF-8.
*/

/*!
  Sets the database environment to \a environment and loads the settings of the
  databases for it, i.e.\ the section of the database.ini and the settings files
  of the KVS. Call this function before connecting to the databases, because the
  connections already opened aren't changed.
  \sa databaseEnvironment()
*/
void TWebApplication::setDatabaseEnvironment(const QString &environment)
{
    if (environment != _dbEnvironment) {
        _dbEnvironment = environment;
        loadDatabaseSettings();
    }
}

/*!
  \fn QString TWebApplication::databaseEnvironment() const
  Returns the database environment, such as "product", "dev" or "test", which is
  the name of the section loaded from the database.ini and the settings files of
  the KVS. It is set by the option '-e' of the treefrog command. Default is
  "product".
  \sa setDatabaseEnvironment(const QString &environment)
*/

/*!
  \fn void TWebApplication::watchConsoleSignal();
  Starts watching console signals i.e.\ registers a routine to handle the
  console signals.
*/

/*!
  \fn void TWebApplication::ignoreConsoleSignal();
  Ignores console signals, i.e.\ delivery of console signals will have no effect
  on the process.
*/

/*!
  \fn void TWebApplication::watchUnixSignal(int sig, bool watch);
  Starts watching the UNIX signal, i.e.\ registers a routine to handle the
  signal \a sig.
  \sa ignoreUnixSignal()
*/

/*!
  \fn void TWebApplication::ignoreUnixSignal(int sig, bool ignore)
  Ignores UNIX signals, i.e.\ delivery of the signal will have no effect on
  the process.
  \sa watchUnixSignal()
*/


/*!
  \fn int TWebApplication::signalNumber()
  Returns the integral number of the received signal.
*/

/*!
  \fn int TWebApplication::applicationServerId() const
  Returns the ID of this application server process, which starts from 0. If the
  process isn't an application server, returns -1.
  \sa TJobScheduler
*/
