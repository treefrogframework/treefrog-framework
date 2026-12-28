#include "tbackgroundprocess.h"
#include <QMetaType>
#include <QObject>
#include <TBackgroundProcessHandler>
#include <TWebApplication>

/*!
  \class TBackgroundProcess
  \brief The TBackgroundProcess class is used to start external programs in
  background, without blocking the action.

  Create an object with \a new. To receive the result, pass an object of a
  subclass of TBackgroundProcessHandler. Both are deleted automatically when the
  process finished or failed to start, so don't use them after that; to use them,
  call setAutoDelete(false) before start().

  \code
  auto *process = new TBackgroundProcess;
  process->start("convert", {"in.png", "out.jpg"}, QIODevice::ReadOnly, new ConvertHandler);
  \endcode

  \sa TBackgroundProcessHandler, https://doc.qt.io/qt-6/qprocess.html
*/


/*!
  Constructor. The object is moved to the thread for background processes, so
  \a parent should be a null pointer.
*/
TBackgroundProcess::TBackgroundProcess(QObject *parent) :
    QProcess(parent)
{
    // Queued, so that this object is deleted after the handler
    QObject::connect(this, &QProcess::finished, this, &TBackgroundProcess::handleFinished, Qt::QueuedConnection);
    QObject::connect(this, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {  // finished() isn't emitted
            handleFinished();
        }
    }, Qt::QueuedConnection);

    moveToThread(Tf::app()->databaseContextMainThread());
}


/*!
  Connects the signals to the \a handler. Internal use only.
*/
void TBackgroundProcess::connectToSlots(TBackgroundProcessHandler *handler)
{
    if (handler) {
        QObject::connect(this, SIGNAL(finished(int, QProcess::ExitStatus)), handler, SLOT(handleFinished(int, QProcess::ExitStatus)));
        QObject::connect(this, SIGNAL(readyReadStandardError()), handler, SLOT(handleReadyReadStandardError()));
        QObject::connect(this, SIGNAL(readyReadStandardOutput()), handler, SLOT(handleReadyReadStandardOutput()));
        QObject::connect(this, SIGNAL(started()), handler, SLOT(handleStarted()));
        QObject::connect(this, SIGNAL(stateChanged(QProcess::ProcessState)), handler, SLOT(handleStateChanged(QProcess::ProcessState)));
        QObject::connect(this, SIGNAL(errorOccurred(QProcess::ProcessError)), handler, SLOT(handleErrorOccurred(QProcess::ProcessError)));
        QObject::connect(this, SIGNAL(finished(int, QProcess::ExitStatus)), handler, SLOT(deleteAutoDeleteHandler()));
        QObject::connect(this, &QProcess::errorOccurred, handler, [handler](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {  // finished() isn't emitted
                handler->deleteAutoDeleteHandler();
            }
        });
        QObject::connect(this, &QObject::destroyed, handler, [handler]() { handler->_process = nullptr; });

        handler->_process = this;
    }
}


/*!
  Starts the \a program with the \a arguments in background and returns
  immediately. Its events are notified to the \a handler. If the program can't be
  started, TBackgroundProcessHandler::handleErrorOccurred() is called.
*/
void TBackgroundProcess::start(const QString &program, const QStringList &arguments, OpenMode mode, TBackgroundProcessHandler *handler)
{
    connectToSlots(handler);
    QMetaObject::invokeMethod(this, "callStart", Qt::QueuedConnection,
        Q_ARG(QString, program),
        Q_ARG(QStringList, arguments),
        Q_ARG(int, mode));
}


/*!
  Starts the program \a command without arguments. The \a command is not split
  into a program and arguments; to pass arguments, use the other overload.
*/
void TBackgroundProcess::start(const QString &command, OpenMode mode, TBackgroundProcessHandler *handler)
{
    connectToSlots(handler);
    QMetaObject::invokeMethod(this, "callStart", Qt::QueuedConnection,
        Q_ARG(QString, command),
        Q_ARG(QStringList, QStringList()),
        Q_ARG(int, mode));
}


/*!
  Starts the program set by QProcess::setProgram() with the arguments set by
  QProcess::setArguments().
*/
void TBackgroundProcess::start(OpenMode mode, TBackgroundProcessHandler *handler)
{
    connectToSlots(handler);
    QMetaObject::invokeMethod(this, "callStart", Qt::QueuedConnection,
        Q_ARG(QString, QString()),
        Q_ARG(QStringList, QStringList()),
        Q_ARG(int, mode));
}


/*!
  Returns true if this object is deleted automatically when the process finished
  or failed to start. Default is true.
*/
bool TBackgroundProcess::autoDelete() const
{
    return _autoDelete;
}


/*!
  Sets whether this object is deleted automatically when the process finished or
  failed to start. Call this before start().
*/
void TBackgroundProcess::setAutoDelete(bool autoDelete)
{
    _autoDelete = autoDelete;
}


/*!
  Internal use only.
*/
void TBackgroundProcess::handleFinished()
{
    if (_autoDelete) {
        deleteLater();
    }
}


/*!
  Internal use only.
*/
void TBackgroundProcess::callStart(const QString &program, const QStringList &arguments, int mode)
{
    if (program.isEmpty()) {
        QProcess::start((OpenMode)mode);
    } else {
        QProcess::start(program, arguments, (OpenMode)mode);
    }
}

// RegisterMetaType - QProcess::ProcessState
Q_DECLARE_METATYPE(QProcess::ProcessState)

class StaticQProcessProcessStateRegisterMetaType {
public:
    StaticQProcessProcessStateRegisterMetaType() { qRegisterMetaType<QProcess::ProcessState>(); }
};
static StaticQProcessProcessStateRegisterMetaType _staticQProcessProcessStateRegisterMetaType;
