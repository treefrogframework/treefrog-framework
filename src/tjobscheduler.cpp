/* Copyright (c) 2013-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tjobscheduler.h"
#include "tpublisher.h"
#include "tsystemglobal.h"
#include <TWebApplication>

/*!
  \class TJobScheduler
  \brief The TJobScheduler class executes a job periodically in the application
  server.

  Create a subclass that implements job(), and start it in
  ApplicationController::staticInitialize(), which is called when each
  application server process starts.

  \code
  class CleanupJob : public TJobScheduler {
  protected:
      void job() override
      {
          TSqlORMapper<TokenObject> mapper;
          mapper.removeAll(TCriteria(TokenObject::ExpiresAt, TSql::LessThan, QDateTime::currentDateTime()));
      }
  };

  void ApplicationController::staticInitialize()
  {
      static auto *cleanup = new CleanupJob;
      cleanup->start(60 * 1000);  // every minute
  }
  \endcode

  Even if two or more application server processes run, the job is executed only
  in the process whose ID is 0. start() does nothing in the others.

  The job is executed in its own thread, where the databases are available. The
  transactions are committed after job() returned, or rolled back if an exception
  is thrown or rollbackTransaction() is called. If the previous job is still
  running when the interval elapses, the job isn't executed at that time.
  \sa TActionController::publish()
*/

/*!
  Constructor.
*/
TJobScheduler::TJobScheduler() :
    TDatabaseContextThread(),
    _timer(new QTimer)
{
    moveToThread(Tf::app()->thread());
    _timer->moveToThread(Tf::app()->thread());
    _timer->setSingleShot(false);

    QObject::connect(_timer, SIGNAL(timeout()), this, SLOT(start()));
    QObject::connect(this, SIGNAL(startTimer(int)), _timer, SLOT(start(int)));
    QObject::connect(this, SIGNAL(startTimer()), _timer, SLOT(start()));
    QObject::connect(this, SIGNAL(stopTimer()), _timer, SLOT(stop()));
}


/*!
  Destructor.
*/
TJobScheduler::~TJobScheduler()
{
    delete _timer;
}


/*!
  Starts the scheduler with an interval of \a msec milliseconds. The first job is
  executed after the interval elapsed. This function does nothing unless the ID
  of the application server is 0.
  \sa stop(), setSingleShot()
*/
void TJobScheduler::start(int msec)
{
    if (Tf::app()->applicationServerId() == 0) {
        // Starts where applicaraion server ID is 0
        emit startTimer(msec);
        tSystemDebug("TJobScheduler::start msec:{}", msec);
    }
}


/*!
  Restarts the scheduler with the same interval.
*/
void TJobScheduler::restart()
{
    if (Tf::app()->applicationServerId() == 0) {
        emit startTimer();
        tSystemDebug("TJobScheduler::restart");
    }
}


/*!
  Stops the scheduler. A running job isn't interrupted.
*/
void TJobScheduler::stop()
{
    if (Tf::app()->applicationServerId() == 0) {
        emit stopTimer();
        tSystemDebug("TJobScheduler::stop");
    }
}


/*!
  Returns the interval in milliseconds.
*/
int TJobScheduler::interval() const
{
    return _timer->interval();
}


/*!
  Returns true if the job is executed only once; otherwise returns false.
*/
bool TJobScheduler::isSingleShot() const
{
    return _timer->isSingleShot();
}


/*!
  Executes the job only once if \a singleShot is true; otherwise executes it
  at every interval. Default is false. Set this before calling start().
*/
void TJobScheduler::setSingleShot(bool singleShot)
{
    _timer->setSingleShot(singleShot);
}


/*!
  Requests to roll back the transactions after job() returned, instead of
  committing them.
*/
void TJobScheduler::rollbackTransaction()
{
    _rollback = true;
}


/*!
  Sends the \a text message to all the WebSocket clients that subscribe to the
  \a topic.
  \sa TWebSocketEndpoint::subscribe()
*/
void TJobScheduler::publish(const QString &topic, const QString &text)
{
    TPublisher::instance()->publish(topic, text, nullptr);
}


/*!
  Sends the \a binary message to all the WebSocket clients that subscribe to the
  \a topic.
*/
void TJobScheduler::publish(const QString &topic, const QByteArray &binary)
{
    TPublisher::instance()->publish(topic, binary, nullptr);
}


/*!
  Executes the job. Internal use only.
*/
void TJobScheduler::run()
{
    _rollback = false;
    TDatabaseContext::setCurrentDatabaseContext(this);

    try {
        // Executes the job
        job();

        if (_rollback) {
            TDatabaseContext::rollbackTransactions();
        } else {
            TDatabaseContext::commitTransactions();
        }

    } catch (ClientErrorException &e) {
        Tf::warn("Caught ClientErrorException: status code:{}", e.statusCode());
        tSystemWarn("Caught ClientErrorException: status code:{}", e.statusCode());
    } catch (SqlException &e) {
        Tf::error("Caught SqlException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught SqlException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
    } catch (KvsException &e) {
        Tf::error("Caught KvsException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught KvsException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
    } catch (SecurityException &e) {
        Tf::error("Caught SecurityException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught SecurityException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
    } catch (RuntimeException &e) {
        Tf::error("Caught RuntimeException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught RuntimeException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
    } catch (StandardException &e) {
        Tf::error("Caught StandardException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught StandardException: {}  [{}:{}]", e.message(), e.fileName(), e.lineNumber());
    } catch (std::exception &e) {
        Tf::error("Caught Exception: {}", e.what());
        tSystemError("Caught Exception: {}", e.what());
    }

    TDatabaseContext::release();
    TDatabaseContext::setCurrentDatabaseContext(nullptr);

    if (_autoDelete && !_timer->isActive()) {
        connect(this, &TJobScheduler::finished, this, &QObject::deleteLater);
    }
}

/*!
  \fn void TJobScheduler::job()
  Implement the process of the job in this function.
*/

/*!
  \fn bool TJobScheduler::autoDelete() const
  Returns true if this object is deleted automatically after the job. Default is
  false.
*/

/*!
  \fn void TJobScheduler::setAutoDelete(bool autoDelete)
  If \a autoDelete is true, this object is deleted automatically after the job
  finished and the scheduler is no longer active, e.g.\ for a single-shot job.
  The object must have been created with \a new.
*/
