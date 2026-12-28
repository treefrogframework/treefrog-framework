#pragma once
#include "tfnamespace.h"
#include <QString>
#include <QTextStream>
#include <QtCore>
#include <TGlobal>

class TLogger;

namespace Tf {

T_CORE_EXPORT void setupAppLoggers(TLogger *logger = nullptr);  // internal use
T_CORE_EXPORT void releaseAppLoggers();  // internal use
T_CORE_EXPORT void logging(int priority, const QByteArray &msg);

}


class T_CORE_EXPORT TDebug {
public:
    TDebug(int priority) :
        _msgPriority(priority) {}
    TDebug(const TDebug &other);
    ~TDebug();
    TDebug &operator=(const TDebug &other);

    inline TDebug fatal() const { return TDebug(Tf::FatalLevel); }
    inline TDebug error() const { return TDebug(Tf::ErrorLevel); }
    inline TDebug warn() const { return TDebug(Tf::WarnLevel); }
    inline TDebug info() const { return TDebug(Tf::InfoLevel); }
    inline TDebug debug() const { return TDebug(Tf::DebugLevel); }
    inline TDebug trace() const { return TDebug(Tf::TraceLevel); }

    void fatal(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);
    void error(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);
    void warn(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);
    void info(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);
    void debug(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);
    void trace(const char *fmt, ...) const T_ATTRIBUTE_FORMAT(2, 3);

    inline TDebug &operator<<(QChar t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(bool t)
    {
        _ts << (t ? "true" : "false");
        return *this;
    }
    inline TDebug &operator<<(char t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(short t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(unsigned short t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(int t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(unsigned int t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(long t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(unsigned long t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(qint64 t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(quint64 t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(float t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(double t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(const char *t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(const QString &t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(const QLatin1String &t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(const QStringList &t)
    {
        QString str;
        for (auto &s : t) {
            str += "\"";
            str += s;
            str += "\", ";
        }
        str.chop(2);
        _ts << "[" << str << "]";
        return *this;
    }
    inline TDebug &operator<<(const QByteArray &t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(const QByteArrayList &t)
    {
        QByteArray str;
        for (auto &s : t) {
            str += "\"";
            str += s;
            str += "\", ";
        }
        str.chop(2);
        _ts << '[' << str << ']';
        return *this;
    }
    inline TDebug &operator<<(const QVariant &t)
    {
        _ts << t.toString();
        return *this;
    }
    inline TDebug &operator<<(const void *t)
    {
        _ts << t;
        return *this;
    }
    inline TDebug &operator<<(std::nullptr_t)
    {
        _ts << "(nullptr)";
        return *this;
    }

private:
    QString _buffer;
    QTextStream _ts {&_buffer, Tf::WriteOnly};
    int _msgPriority {0};
};
