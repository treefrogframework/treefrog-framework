/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QDir>
#include <QFileInfo>
#include <TLogger>
#include <TSystemGlobal>
#include <TWebApplication>

constexpr auto DEFAULT_TEXT_ENCODING = "DefaultTextEncoding";

const QMap<Tf::LogPriority, QByteArray> priorityHash = {
    {Tf::FatalLevel, "FATAL"},
    {Tf::ErrorLevel, "ERROR"},
    {Tf::WarnLevel, "WARN"},
    {Tf::InfoLevel, "INFO"},
    {Tf::DebugLevel, "DEBUG"},
    {Tf::TraceLevel, "TRACE"},
};


namespace {

QByteArray logLayout;  // Layout of application log
QByteArray logDateTimeFormat;  // DateTime format of application log

}


/*!
  Sets the layout of the application log to \a layout.
*/
void Tf::setAppLogLayout(const QByteArray &layout)
{
    logLayout = layout;
}


/*!
  Sets the format of the timestamp of the application log to \a format.
*/
void Tf::setAppLogDateTimeFormat(const QByteArray &format)
{
    logDateTimeFormat = format;
}


/*!
  \class TLogger
  \brief The TLogger class provides an abstract base of logging functionality.

  This is the base class of the loggers of the application log, which are
  specified in the logger.ini. To output a log from an application, use the
  functions such as Tf::info() and tInfo().
  \sa Tf::info(), tInfo()
*/

/*!
  Constructor.
*/
TLogger::TLogger()
{
}

/*!
  Returns the value for logger setting \a key. If the setting doesn't exist,
  returns \a defaultValue.
*/
QVariant TLogger::settingsValue(const QString &k, const QVariant &defaultValue) const
{
    const auto &settings = Tf::app()->loggerSettings();
    //tSystemDebug("settingsValue: {}", qUtf8Printable(key() + "." + k));
    return settings.value(key() + "." + k, defaultValue);
}

/*!
  Converts the log \a log to its textual representation and returns
  a QByteArray containing the data.
*/
QByteArray TLogger::logToByteArray(const TLog &log) const
{
    return logToByteArray(log, layout(), dateTimeFormat(), encoding());
}

/*!
  Converts the log \a log to its textual representation according to the
  \a layout and returns a QByteArray encoded by the \a encoding. The following
  conversion characters are available in the layout:

  \li %%d : Timestamp, in the format \a dateTimeFormat (ISO 8601 if it is empty)
  \li %%p, %%P : Priority in lowercase or uppercase
  \li %%t, %%T : Thread ID in decimal or hexadecimal
  \li %%i, %%I : Process ID in decimal or hexadecimal
  \li %%e : Duration
  \li %%m : Message
  \li %%n : Newline

  A number after the % sign, such as %%5P, means the minimum width.
*/
QByteArray TLogger::logToByteArray(const TLog &log, const QByteArray &layout, const QByteArray &dateTimeFormat, QStringConverter::Encoding encoding)
{
    static const QString Arg1("%1");

    QByteArray message;
    QByteArray dig;
    message.reserve(layout.length() + log.message.length() + 100);
    int pos = 0;

    while (pos < layout.length()) {
        char c = layout.at(pos++);
        if (c != '%') {
            message.append(c);
            continue;
        }

        dig.resize(0);
        for (;;) {
            if (pos >= layout.length()) {
                message.append('%').append(dig);
                break;
            }

            c = layout.at(pos++);
            if (c >= '0' && c <= '9') {
                dig += c;
                continue;
            }

            switch (c) {
            case 'd':  // {} : timestamp
                if (!dateTimeFormat.isEmpty()) {
                    message.append(log.timestamp.toString(dateTimeFormat).toLatin1());
                } else {
                    message.append(log.timestamp.toString(Qt::ISODate).toLatin1());
                }
                break;

            case 'p':
            case 'P': {  // priority
                QByteArray pri = priorityToString((Tf::LogPriority)log.priority);
                if (c == 'p') {
                    pri = pri.toLower();
                }
                if (!pri.isEmpty()) {
                    message.append(pri);
                    int d = dig.toInt() - pri.length();
                    if (d > 0) {
                        message.append(QByteArray(d, ' '));
                    }
                }
                break;
            }

            case 't':
            case 'T': {  // %t or %T : thread ID (dec or hex)
                const QChar fillChar = (dig.length() > 0 && dig[0] == '0') ? QLatin1Char('0') : QLatin1Char(' ');
                message.append(Arg1.arg((qulonglong)log.threadId, dig.toInt(), ((c == 't') ? 10 : 16), fillChar).toLatin1());
                break;
            }

            case 'i':
            case 'I': {  // %i or %I : PID (dec or hex)
                const QChar fillChar = (dig.length() > 0 && dig[0] == '0') ? QLatin1Char('0') : QLatin1Char(' ');
                message.append(Arg1.arg(log.pid, dig.toInt(), ((c == 'i') ? 10 : 16), fillChar).toLatin1());
                break;
            }

            case 'n':  // %n : newline
                message.append('\n');
                break;

            case 'm':  // %m : message
                message.append(log.message);
                break;

            case 'e':
                if (dig.isEmpty()) {
                    message.append(QString::number(log.duration).toLatin1());
                } else {
                    const QChar fillChar = (dig[0] == '0') ? QLatin1Char('0') : QLatin1Char(' ');
                    message.append(Arg1.arg(log.duration, dig.toInt(), 10, fillChar).toLatin1());
                }
                break;

            case '%':
                message.append('%').append(dig);
                dig.resize(0);
                continue;
                break;

            default:
                message.append('%').append(dig).append(c);
                break;
            }
            break;
        }
    }

    return QStringEncoder(encoding).encode(QString::fromLocal8Bit(message.data(), message.length()));
}

/*!
  Returns the name of the \a priority, such as "ERROR".
*/
QByteArray TLogger::priorityToString(Tf::LogPriority priority)
{
    return priorityHash.value(priority);
}

/*!
  Returns the encoding of the log, which is set by the setting
  \a DefaultTextEncoding in the logger.ini. Default is UTF-8.
*/
QStringConverter::Encoding TLogger::encoding() const
{
    if (!_encoding) {
        auto &settings = Tf::app()->loggerSettings();
        QByteArray codecName = settings.value(DEFAULT_TEXT_ENCODING).toByteArray().trimmed();
        if (!codecName.isEmpty()) {
            auto enc = QStringConverter::encodingForName(codecName);
            if (enc) {
                _encoding = enc;
                tSystemDebug("set log text codec: {}", QStringConverter::nameForEncoding(_encoding.value()));
            } else {
                tSystemError("log text codec matching the name could be not found: {}", (const char *)codecName.data());
            }
        }

        if (!_encoding) {
            _encoding = QStringConverter::Utf8;
        }
    }
    return _encoding.value();
}

/*!
  Returns a reference to the value of the setting \a Layout. Default is "%m%n".
  \sa logToByteArray()
*/
const QByteArray &TLogger::layout() const
{
    if (logLayout.isEmpty()) {
        logLayout = settingsValue("Layout", "%m%n").toByteArray();
    }
    return logLayout;
}

/*!
  Returns a reference to the value of the setting \a DateTimeFormat. Default is
  "yyyy-MM-dd hh:mm:ss".
*/
const QByteArray &TLogger::dateTimeFormat() const
{
    if (logDateTimeFormat.isEmpty()) {
        logDateTimeFormat = settingsValue("DateTimeFormat", "yyyy-MM-dd hh:mm:ss").toByteArray();
    }
    return logDateTimeFormat;
}

/*!
  Returns the value of the setting \a Threshold. Logs of a lower priority than it
  aren't output. Default is Tf::TraceLevel.
*/
Tf::LogPriority TLogger::threshold() const
{
    if ((int)_threshold < 0) {
        QByteArray pri = settingsValue("Threshold", "trace").toByteArray().toUpper().trimmed();
        _threshold = priorityHash.key(pri, Tf::TraceLevel);
    }
    return _threshold;
}

/*!
  Returns a reference to the absolute path of the setting \a Target, which is the
  output file. Default is "log/app.log".
*/
const QString &TLogger::target() const
{
    if (_target.isEmpty()) {
        QString logtarget = settingsValue("Target", "log/app.log").toString().trimmed();
        if (!logtarget.isEmpty()) {
            QFileInfo fi(logtarget);
            _target = (fi.isAbsolute()) ? fi.absoluteFilePath() : Tf::app()->webRootPath() + fi.filePath();

            QDir dir = QFileInfo(_target).dir();
            if (!dir.exists()) {
                // Created a directory
                dir.mkpath(".");
            }
        } else {
            tSystemWarn("Empty file name for application log.");
        }
    }
    return _target;
}


/*!
  \fn virtual QString TLogger::key() const
  Returns a key that this logger plugin supports.
*/

/*!
  \fn virtual bool TLogger::isMultiProcessSafe() const
  Returns true if the implementation is guaranteed to be free of race
  conditions when accessed by multiple processes simultaneously; otherwise
  returns false.
*/

/*!
  \fn virtual bool TLogger::open()
  Opens the device for logging. Returns true if successful; otherwise returns
  false. This function should be called from any reimplementations of open().
*/

/*!
  \fn virtual void TLogger::close()
  Closes the device. This function should be called from any reimplementations
  of close().
*/

/*!
  \fn virtual bool TLogger::isOpen() const
  Returns true if the device is open; otherwise returns false.
  This function should be called from any reimplementations of isOpen().
*/

/*!
  \fn virtual void TLogger::log(const TLog &log)
  Writes the log \a log to the device.
  This function should be called from any reimplementations of log().
*/

/*!
  \fn virtual void TLogger::flush()
  Flushes any buffered data to the device.
  This function should be called from any reimplementations of flush().
*/

/*!
  \fn virtual void TLogger::log(const QByteArray &)
  Writes the message to the device. This function must be thread-safe.
*/

/*!
  \fn virtual TLogger::~TLogger()
  Destructor.
*/
