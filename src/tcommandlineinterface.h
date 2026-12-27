#pragma once
#include "tkvsdatabasepool.h"
#include "tsqldatabasepool.h"
#include <TActionThread>
#include <TSystemGlobal>
#include <TStdErrSystemLogger>
#include <TStdOutLogger>
#include <TWebApplication>
#include <TAppSettings>
#include <TLogger>
#include <QtCore>


/*!
  \def TF_CLI_MAIN(STATICFUNCTION)
  Defines the main() function of a command-line program that uses the models and
  the databases of an application. The function STATICFUNCTION, which returns the
  exit code as int, is executed in a thread with a database context. The
  transactions are committed after it returned.

  \code
  #include <TCommandLineInterface>
  #include "blog.h"

  static int countBlogs()
  {
      std::printf("%d\n", (int)Blog::getAll().count());
      return 0;
  }

  TF_CLI_MAIN(countBlogs)
  \endcode

  The root directory of the application is given as an argument of the program,
  or the current directory is used. The option "-e" specifies the database
  environment; default is "product".
*/
#define TF_CLI_MAIN(STATICFUNCTION)                                                                                 \
    int main(int argc, char *argv[])                                                                                \
    {                                                                                                               \
        class Thread : public TActionThread {                                                                       \
        public:                                                                                                     \
            Thread() : TActionThread(0), returnCode(0) { }                                                          \
            volatile int returnCode;                                                                                \
        protected:                                                                                                  \
            virtual void run()                                                                                      \
            {                                                                                                       \
                returnCode = STATICFUNCTION();                                                                      \
                commitTransactions();                                                                               \
                QEventLoop eventLoop;                                                                               \
                while (eventLoop.processEvents()) { }                                                               \
            }                                                                                                       \
        };                                                                                                          \
        TWebApplication app(argc, argv);                                                                            \
        Tf::setupSystemLogger(new TStdErrSystemLogger);                                                             \
        Tf::setupQueryLogger();                                                                                     \
        app.setMultiProcessingModule(TWebApplication::MultiProcessingModule::Thread);                               \
        int idx = QCoreApplication::arguments().indexOf("-e");                                                      \
        QString env = (idx > 0) ? QCoreApplication::arguments().value(idx + 1) : QString("product");                \
        app.setDatabaseEnvironment(env);                                                                            \
        Thread thread;                                                                                              \
        QObject::connect(&thread, SIGNAL(finished()), &app, SLOT(quit()));                                          \
        thread.start();                                                                                             \
        app.exec();                                                                                                 \
        Tf::releaseAppLoggers();                                                                                    \
        Tf::releaseQueryLogger();                                                                                   \
        return thread.returnCode;                                                                                   \
    }
