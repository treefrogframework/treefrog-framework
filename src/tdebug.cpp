/* Copyright (c) 2017-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tbasiclogstream.h"
#include "tloggerfactory.h"
#include "tsystemglobal.h"
#include <TDebug>
#include <TfCore>
#include <TAppSettings>
#include <TLog>
#include <TLogger>
#include <TWebApplication>

/*!
  \class TDebug
  \brief The TDebug class provides an output stream to the application log.

  Use this class through the functions tFatal(), tError(), tWarn(), tInfo(),
  tDebug() and tTrace(). The message is written when the object is destroyed.
  The destinations, the layout and the threshold of the log are defined in
  config/logger.ini.

  \code
  tDebug() << "id:" << id;
  tDebug("id: %d", id);        // printf style
  Tf::debug("id: {}", id);     // std::format style
  \endcode
  \sa Tf::debug()
*/

namespace {

TAbstractLogStream *stream = nullptr;
QList<TLogger *> loggers;
QTimer *flushTimer = nullptr;

/*!
  Flushes all the loggers.
*/
void flushAppLoggers()
{
    if (stream) {
        stream->flush();
    }
}

}

/*!
  Sets up all the loggers set in the logger.ini.
  This function is for internal use only.
*/
void Tf::setupAppLoggers(TLogger *logger)
{
    if (stream) {
        return;
    }

    if (logger) {
        loggers << logger;
    } else {
        const QStringList loggerList = Tf::app()->loggerSettings().value("Loggers").toString().split(' ', Tf::SkipEmptyParts);

        for (auto &lg : loggerList) {
            TLogger *lgr = TLoggerFactory::create(lg);
            if (lgr) {
                loggers << lgr;
                tSystemDebug("Logger added: {}", lgr->key());
            }
        }
    }

    if (loggers.isEmpty()) {
        return;
    }

    stream = new TBasicLogStream(loggers);

    // Starts flash timer for appliation logger
    flushTimer = new QTimer();
    QObject::connect(flushTimer, &QTimer::timeout, flushAppLoggers);
    flushTimer->start(2000);  // 2 seconds
}

/*!
  Releases all the loggers.
  This function is for internal use only.
*/
void Tf::releaseAppLoggers()
{
    delete stream;
    stream = nullptr;

    for (auto *logger : (const QList<TLogger *> &)loggers) {
        delete logger;
    }
    loggers.clear();
}


/*!
  Writes the message \a msg with the \a priority, a value of Tf::LogPriority, to
  the application log. Usually use the functions such as Tf::error() or
  Tf::info() instead of this.
*/
void Tf::logging(int priority, const QByteArray &msg)
{
    if (stream) {
        TLog log(priority, msg);
        stream->writeLog(log);
    }
}


static void tLogging(int priority, const char *msg, va_list ap)
{
    if (stream) {
        TLog log(priority, QString::vasprintf(msg, ap).toLocal8Bit());
        stream->writeLog(log);
    }
}


/*!
  Destructor. Writes the message to the application log.
*/
TDebug::~TDebug()
{
    _ts.flush();
    if (!_buffer.isNull()) {
        TLog log(_msgPriority, _buffer.toLocal8Bit());
        if (stream) {
            stream->writeLog(log);
        }
    }
}


/*!
  Copy constructor.
*/
TDebug::TDebug(const TDebug &other) :
    _buffer(other._buffer), _ts(&_buffer, QIODevice::WriteOnly), _msgPriority(other._msgPriority)
{
}


/*!
  Assignment operator.
*/
TDebug &TDebug::operator=(const TDebug &other)
{
    _buffer = other._buffer;
    _ts.setString(&_buffer, QIODevice::WriteOnly);
    _msgPriority = other._msgPriority;
    return *this;
}

/*!
  Writes the fatal message, formatted according to the printf-style format
  string \a fmt, to the application log. If the option ApplicationAbortOnFatal is
  true in application.ini, the process is aborted.
*/
void TDebug::fatal(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::FatalLevel, fmt, ap);
    va_end(ap);
    flushAppLoggers();

    if (Tf::appSettings()->value(Tf::ApplicationAbortOnFatal).toBool()) {
#if defined(Q_OS_UNIX)
        abort();  // trap; generates core dump
#else
        std::exit(-1);
#endif
    }
}

/*!
  Writes the error message, formatted according to the printf-style format
  string \a fmt, to the application log.
*/
void TDebug::error(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::ErrorLevel, fmt, ap);
    va_end(ap);
    flushAppLoggers();
}

/*!
  Writes the warning message, formatted according to the printf-style format
  string \a fmt, to the application log.
*/
void TDebug::warn(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::WarnLevel, fmt, ap);
    va_end(ap);
    flushAppLoggers();
}

/*!
  Writes the information message, formatted according to the printf-style format
  string \a fmt, to the application log.
*/
void TDebug::info(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::InfoLevel, fmt, ap);
    va_end(ap);
}

/*!
  Writes the debug message, formatted according to the printf-style format
  string \a fmt, to the application log.
*/
void TDebug::debug(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::DebugLevel, fmt, ap);
    va_end(ap);
}

/*!
  Writes the trace message, formatted according to the printf-style format
  string \a fmt, to the application log.
*/
void TDebug::trace(const char *fmt, ...) const
{
    va_list ap;
    va_start(ap, fmt);
    tLogging(Tf::TraceLevel, fmt, ap);
    va_end(ap);
}

/*!
  \fn TDebug::TDebug(int priority)
  Constructs a stream of the \a priority, a value of Tf::LogPriority.
*/
