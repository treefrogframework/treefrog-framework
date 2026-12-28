#include "TBackgroundProcessHandler"
#include "TWebApplication"

/*!
  \class TBackgroundProcessHandler
  \brief The TBackgroundProcessHandler class is used to handle events of a
  background process.

  Create a subclass and override handleFinished() and other handlers as needed.
  Q_OBJECT macro is required in the subclass.

  \code
  class ConvertHandler : public TBackgroundProcessHandler {
      Q_OBJECT
  protected slots:
      void handleFinished(int exitCode, QProcess::ExitStatus exitStatus) override
      {
          if (exitStatus != QProcess::NormalExit || exitCode != 0) {
              Tf::error("Conversion failed: {}", backgroundProcess()->readAllStandardError());
          }
      }
  };
  \endcode

  The handlers are called after the action returned, so the controller can't be
  used in them.
  \sa TBackgroundProcess
*/


/*!
  Constructor. The \a parent should be a null pointer.
*/
TBackgroundProcessHandler::TBackgroundProcessHandler(QObject *parent) :
    QObject(parent),
    TDatabaseContext()
{
    moveToThread(Tf::app()->databaseContextMainThread());
}


/*!
  Returns true if this handler is deleted automatically when the process
  finished or failed to start. Default is true.
*/
bool TBackgroundProcessHandler::autoDelete() const
{
    return _autoDelete;
}


/*!
  Sets whether this handler is deleted automatically when the process finished or
  failed to start.
*/
void TBackgroundProcessHandler::setAutoDelete(bool autoDelete)
{
    _autoDelete = autoDelete;
}


/*!
  Internal use only.
*/
void TBackgroundProcessHandler::deleteAutoDeleteHandler()
{
    if (_autoDelete) {
        deleteLater();
    }
}

/*!
  \fn TBackgroundProcess *TBackgroundProcessHandler::backgroundProcess() const
  Returns the process, from which the outputs can be read. Returns a null pointer
  after the process was deleted.
*/

/*!
  \fn void TBackgroundProcessHandler::handleFinished(int exitCode, QProcess::ExitStatus exitStatus)
  This handler is called when the process finished. It must be implemented.
*/

/*!
  \fn void TBackgroundProcessHandler::handleReadyReadStandardError()
  This handler is called when the process has written data to the standard error.
*/

/*!
  \fn void TBackgroundProcessHandler::handleReadyReadStandardOutput()
  This handler is called when the process has written data to the standard output.
*/

/*!
  \fn void TBackgroundProcessHandler::handleStarted()
  This handler is called when the process has started.
*/

/*!
  \fn void TBackgroundProcessHandler::handleStateChanged(QProcess::ProcessState)
  This handler is called when the state of the process changed.
*/

/*!
  \fn void TBackgroundProcessHandler::handleErrorOccurred(QProcess::ProcessError)
  This handler is called when an error occurred with the process. If the process
  failed to start, i.e.\ the error is QProcess::FailedToStart, handleFinished()
  isn't called, and the process and this handler are deleted automatically.
*/
