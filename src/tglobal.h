#pragma once
constexpr auto TF_VERSION_STR = "2.13.0";
constexpr auto TF_VERSION_NUMBER = 0x020d00;
constexpr auto TF_SRC_REVISION = 3192;

#include <QMetaType>
#include <QIODevice>
#include <QtGlobal>
#include <type_traits>
#include <version>


#if (!defined(Q_OS_WIN) && defined(__cpp_lib_format)) || (defined(_MSC_VER) && _MSC_VER >= 1930)  // std::format
#define TF_HAVE_STD_FORMAT
#endif

#define T_DEFINE_CONTROLLER(TYPE) T_DEFINE_TYPE(TYPE)
#define T_DEFINE_VIEW(TYPE) T_DEFINE_TYPE(TYPE)
#define T_DEFINE_TYPE(TYPE)                                                                          \
    class Static##TYPE##Definition {                                                                 \
    public:                                                                                          \
        Static##TYPE##Definition() noexcept                                                          \
        {                                                                                            \
            Tf::objectFactories()->insert(QByteArray(#TYPE).toLower(), []() { return new TYPE(); }); \
        }                                                                                            \
    };                                                                                               \
    static Static##TYPE##Definition _static##TYPE##Definition;

// do no longer exist in qt6, qRegisterMetaTypeStreamOperators().
#define T_REGISTER_STREAM_OPERATORS(TYPE)

#define T_DEFINE_PROPERTY(TYPE, PROPERTY)                                   \
    inline void set##PROPERTY(const TYPE &v__) noexcept { PROPERTY = v__; } \
    inline TYPE get##PROPERTY() const noexcept { return PROPERTY; }


#if defined(Q_CC_GNU) && !defined(__INSURE__)
#if defined(Q_CC_MINGW) && !defined(Q_CC_CLANG)
#define T_ATTRIBUTE_FORMAT(A, B) __attribute__((format(gnu_printf, (A), (B))))
#else
#define T_ATTRIBUTE_FORMAT(A, B) __attribute__((format(printf, (A), (B))))
#endif
#else
#define T_ATTRIBUTE_FORMAT(A, B)
#endif


#define T_EXPORT(VAR)                                            \
    do {                                                         \
        QVariant ___##VAR##_;                                    \
        ___##VAR##_.setValue(VAR);                               \
        Tf::currentController()->exportVariant(QLatin1String(#VAR), (___##VAR##_), true); \
    } while (0)
#define texport(VAR) T_EXPORT(VAR)

#define T_EXPORT_UNLESS(VAR)                                      \
    do {                                                          \
        QVariant ___##VAR##_;                                     \
        ___##VAR##_.setValue(VAR);                                \
        Tf::currentController()->exportVariant(QLatin1String(#VAR), (___##VAR##_), false); \
    } while (0)
#define texportUnless(VAR) T_EXPORT_UNLESS(VAR)

#define T_FETCH(TYPE, VAR) TYPE VAR = variant(QLatin1String(#VAR)).value<TYPE>()
#define tfetch(TYPE, VAR) T_FETCH(TYPE, VAR)

#define T_FETCH_V(TYPE, VAR, DEFAULT) TYPE VAR = (hasVariant(QLatin1String(#VAR))) ? (variant(QLatin1String(#VAR)).value<TYPE>()) : (DEFAULT)
#define tfetchv(TYPE, VAR, DEFAULT) T_FETCH_V(TYPE, VAR, DEFAULT)

#define T_EHEX(VAR)                                      \
    do {                                                 \
        auto ___##VAR##_ = variant(QLatin1String(#VAR)); \
        int ___##VAR##_type = (___##VAR##_).typeId();    \
        switch (___##VAR##_type) {                       \
        case QMetaType::QJsonValue:                      \
            eh((___##VAR##_).toJsonValue());             \
            break;                                       \
        case QMetaType::QJsonObject:                     \
            eh((___##VAR##_).toJsonObject());            \
            break;                                       \
        case QMetaType::QJsonArray:                      \
            eh((___##VAR##_).toJsonArray());             \
            break;                                       \
        case QMetaType::QJsonDocument:                   \
            eh((___##VAR##_).toJsonDocument());          \
            break;                                       \
        case QMetaType::QVariantMap:                     \
            eh((___##VAR##_).toMap());                   \
            break;                                       \
        default:                                         \
            eh(___##VAR##_);                             \
        }                                                \
    } while (0)

#define tehex(VAR) T_EHEX(VAR)

#define T_EHEX_V(VAR, DEFAULT)                                         \
    do {                                                               \
        auto ___##VAR##_ = variant(QLatin1String(#VAR));               \
        if ((___##VAR##_).isNull()) {                                  \
            eh(DEFAULT);                                               \
        } else {                                                       \
            T_EHEX(VAR);                                               \
        }                                                              \
    } while (0)

#define tehexv(VAR, DEFAULT) T_EHEX_V(VAR, DEFAULT)

// alias of tehexv
#define T_EHEX2(VAR, DEFAULT) T_EHEX_V(VAR, DEFAULT)
#define tehex2(VAR, DEFAULT) T_EHEX2(VAR, DEFAULT)

#define T_ECHOEX(VAR)                                    \
    do {                                                 \
        auto ___##VAR##_ = variant(QLatin1String(#VAR)); \
        int ___##VAR##_type = (___##VAR##_).typeId();    \
        switch (___##VAR##_type) {                       \
        case QMetaType::QJsonValue:                      \
            echo((___##VAR##_).toJsonValue());           \
            break;                                       \
        case QMetaType::QJsonObject:                     \
            echo((___##VAR##_).toJsonObject());          \
            break;                                       \
        case QMetaType::QJsonArray:                      \
            echo((___##VAR##_).toJsonArray());           \
            break;                                       \
        case QMetaType::QJsonDocument:                   \
            echo((___##VAR##_).toJsonDocument());        \
            break;                                       \
        case QMetaType::QVariantMap:                     \
            echo((___##VAR##_).toMap());                 \
            break;                                       \
        default:                                         \
            echo(___##VAR##_);                           \
        }                                                \
    } while (0)


#define techoex(VAR) T_ECHOEX(VAR)

#define T_ECHOEX_V(VAR, DEFAULT)                                       \
    do {                                                               \
        auto ___##VAR##_ = variant(QLatin1String(#VAR));               \
        if ((___##VAR##_).isNull()) {                                  \
            echo(DEFAULT);                                             \
        } else {                                                       \
            T_ECHOEX(VAR);                                             \
        }                                                              \
    } while (0)

#define techoexv(VAR, DEFAULT) T_ECHOEX_V(VAR, DEFAULT)

// alias of techoexv
#define T_ECHOEX2(VAR, DEFAULT) T_ECHOEX_V(VAR, DEFAULT)
#define techoex2(VAR, DEFAULT) T_ECHOEX2(VAR, DEFAULT)

#define T_FLASH(VAR)                                  \
    do {                                              \
        QVariant ___##VAR##_;                         \
        ___##VAR##_.setValue(VAR);                    \
        Tf::currentController()->setFlash(QLatin1String(#VAR), (___##VAR##_)); \
    } while (0)

#define tflash(VAR) T_FLASH(VAR)

#define T_VARIANT(VAR) (variant(QLatin1String(#VAR)).toString())


#include "tfexception.h"
#include "tfnamespace.h"
#include "tdeclexport.h"
#include <TDebug>
#include <cstdint>
#include <cstring>
#include <functional>
#include <algorithm>


T_CORE_EXPORT bool getAbortOnFatalFlag();


inline TDebug tFatal()
{
    return TDebug(Tf::FatalLevel);
}

inline TDebug tError()
{
    return TDebug(Tf::ErrorLevel);
}

inline TDebug tWarn()
{
    return TDebug(Tf::WarnLevel);
}

inline TDebug tInfo()
{
    return TDebug(Tf::InfoLevel);
}

inline TDebug tDebug()
{
    return TDebug(Tf::DebugLevel);
}

inline TDebug tTrace()
{
    return TDebug(Tf::TraceLevel);
}

template <typename... Args>
inline void tFatal(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).fatal("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).fatal(fmt, std::forward<Args>(args)...);
    }

    if (getAbortOnFatalFlag()) {
#if defined(Q_OS_UNIX)
        abort();  // trap; generates core dump
#else
        std::exit(-1);
#endif
    }
}

template <typename... Args>
inline void tError(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).error("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).error(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
inline void tWarn(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).warn("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).warn(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
inline void tInfo(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).info("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).info(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
inline void tDebug(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).debug("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).debug(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
inline void tTrace(const char *fmt, Args&&... args)
{
    if constexpr (sizeof...(Args) == 0) {
        TDebug(Tf::FatalLevel).trace("%s", fmt);
    } else {
        TDebug(Tf::FatalLevel).trace(fmt, std::forward<Args>(args)...);
    }
}


#ifdef TF_HAVE_STD_FORMAT  // std::format
#include <format>

namespace std {
    template<>
    struct formatter<QByteArray, char> : formatter<string, char> {
        auto format(const QByteArray &ba, format_context &ctx) const {
            return formatter<string, char>::format(ba.toStdString(), ctx);
        }
    };

    template<>
    struct formatter<QString, char> : formatter<string, char> {
        auto format(const QString &str, format_context &ctx) const {
            return formatter<string, char>::format(str.toStdString(), ctx);
        }
    };

    template<class S1, class S2>
    struct formatter<QStringBuilder<S1, S2>, char> : formatter<string, char> {
        auto format(const QStringBuilder<S1, S2> &sb, format_context &ctx) const {
            return formatter<string, char>::format(QString(sb).toStdString(), ctx);
        }
    };
}

#endif

class TWebApplication;
class TActionContext;
class TAbstractController;
class TAbstractActionContext;
class TAppSettings;
class TDatabaseContext;
class TCache;
class TSqlDatabase;

namespace Tf {

T_CORE_EXPORT TWebApplication *app() noexcept;
T_CORE_EXPORT TAppSettings *appSettings() noexcept;
T_CORE_EXPORT const QVariantMap &conf(const QString &configName) noexcept;
T_CORE_EXPORT void msleep(int64_t msecs) noexcept;
T_CORE_EXPORT int64_t getMSecsSinceEpoch();

// Thread-safe std::random number generator
T_CORE_EXPORT uint32_t rand32_r() noexcept;
T_CORE_EXPORT uint64_t rand64_r() noexcept;
T_CORE_EXPORT uint64_t random(uint64_t min, uint64_t max) noexcept;
T_CORE_EXPORT uint64_t random(uint64_t max) noexcept;

T_CORE_EXPORT TCache *cache() noexcept;
T_CORE_EXPORT TAbstractController *currentController();
inline const TAbstractController *constCurrentController() { return currentController(); }
T_CORE_EXPORT TDatabaseContext *currentDatabaseContext();
T_CORE_EXPORT TSqlDatabase &currentSqlDatabase(int id) noexcept;
T_CORE_EXPORT QMap<QByteArray, std::function<QObject *()>> *objectFactories() noexcept;

// LZ4 lossless compression algorithm
T_CORE_EXPORT QByteArray lz4Compress(const char *data, int nbytes, int compressionLevel = 1) noexcept;
T_CORE_EXPORT QByteArray lz4Compress(const QByteArray &data, int compressionLevel = 1) noexcept;
T_CORE_EXPORT QByteArray lz4Uncompress(const char *data, int nbytes) noexcept;
T_CORE_EXPORT QByteArray lz4Uncompress(const QByteArray &data) noexcept;

// Scope-Exit Function Class
template<typename Func>
class ScopeExitFunction {
public:
    explicit ScopeExitFunction(Func&& func) : _func(std::move(func)) {}
    ~ScopeExitFunction() noexcept { _func(); }
private:
    Func _func;
};

#ifdef TF_HAVE_STD_FORMAT  // std::format

// Logging for developer

/*!
  Outputs the fatal message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void fatal(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::FatalLevel, QByteArray::fromStdString(msg));

    if (getAbortOnFatalFlag()) {
#if defined(Q_OS_UNIX)
        abort();  // trap; generates core dump
#else
        std::exit(-1);
#endif
    }
}

/*!
  Outputs the error message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void error(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::ErrorLevel, QByteArray::fromStdString(msg));
}

/*!
  Outputs the warning message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void warn(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::WarnLevel, QByteArray::fromStdString(msg));
}

/*!
  Outputs the information message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void info(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::InfoLevel, QByteArray::fromStdString(msg));
}

/*!
  Outputs the debug message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void debug(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::DebugLevel, QByteArray::fromStdString(msg));
}

/*!
  Outputs the trace message to the log file, formatting \a args according to the format string \a fmt.
  \see https://en.cppreference.com/w/cpp/utility/format/format
*/
template<typename... Args>
void trace(const std::format_string<Args...> &fmt, Args&&... args)
{
    std::string msg = std::format(fmt, std::forward<Args>(args)...);
    Tf::logging(Tf::TraceLevel, QByteArray::fromStdString(msg));
}

#else

template<typename... Args>
QByteArray simple_format(const std::string &format, Args&&... args)
{
    QByteArray res;
    const size_t len = format.size();
    constexpr int cnt = sizeof...(args);
    // QVariant can't be constructed from 'char *', 'long', 'unsigned long' and 'std::string'
    [[maybe_unused]] auto toVariant = [](const auto &arg) {
        using Type = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<Type, char *>) {
            return QVariant(static_cast<const char *>(arg));
        } else if constexpr (std::is_same_v<Type, long>) {
            return QVariant(static_cast<qlonglong>(arg));
        } else if constexpr (std::is_same_v<Type, unsigned long>) {
            return QVariant(static_cast<qulonglong>(arg));
        } else if constexpr (std::is_same_v<Type, std::string>) {
            return QVariant(QByteArray::fromStdString(arg));
        } else {
            return QVariant(arg);
        }
    };
    QVariantList vars = { toVariant(args)... };

    size_t pos = 0;
    int argidx = 0;
    res.reserve(len * 2);

    while (pos < len) {
        if (format[pos] == '{') {
            if (pos + 1 < len && format[pos + 1] == '}') {
                if (argidx < cnt) {
                    res += vars[argidx].toByteArray();
                    argidx++;
                    pos += 2; // Skip 2 characters, '{}'
                    continue;
                }
            } else {
                auto e = format.find('}', pos + 2);
                if (e != std::string::npos && argidx < cnt) {
                    auto sz = e - pos - 1;
                    auto subs = format.substr(pos + 1, sz);
                    if (subs == ":x") {
                        auto num = vars[argidx].toULongLong();
                        res += QString::number(num, 16).toLatin1();
                    } else if (subs == ":#x") {
                        auto num = vars[argidx].toULongLong();
                        res += "0x";
                        res += QString::number(num, 16).toLatin1();
                    } else {
                        // other format
                        res += vars[argidx].toByteArray();
                    }
                    argidx++;
                    pos += sz + 2;
                    continue;
                }
            }
        }
        res += format[pos++];
    }
    return res;
}

// Logging for developer
template<typename... Args>
void fatal(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::FatalLevel, msg);

    if (getAbortOnFatalFlag()) {
#if defined(Q_OS_UNIX)
        abort();  // trap; generates core dump
#else
        std::exit(-1);
#endif
    }
}

template<typename... Args>
void error(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::ErrorLevel, msg);
}

template<typename... Args>
void warn(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::WarnLevel, msg);
}

template<typename... Args>
void info(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::InfoLevel, msg);
}

template<typename... Args>
void debug(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::DebugLevel, msg);
}

template<typename... Args>
void trace(const std::string &fmt, Args&&... args)
{
    auto msg = simple_format(std::string(fmt), std::forward<Args>(args)...);
    Tf::logging(Tf::TraceLevel, msg);
}

#endif

constexpr auto CR = "\x0d";
constexpr auto LF = "\x0a";
constexpr auto CRLF = "\x0d\x0a";
constexpr auto CRLFCRLF = "\x0d\x0a\x0d\x0a";
}
