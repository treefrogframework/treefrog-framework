/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "lz4.h"
#include "tdatabasecontextthread.h"
#include "tsystemglobal.h"
#include <QBuffer>
#include <QDataStream>
#include <TActionContext>
#include <TActionController>
#include <TActionThread>
#include <TAppSettings>
#include <TCache>
#include <TDatabaseContext>
#include <TGlobal>
#include <TWebApplication>
#ifdef Q_OS_LINUX
#include <TMultiplexingServer>
#include <TActionWorker>
#include "turingserver.h"
#include "tactioncontextroutine.h"
#endif
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif
#include <climits>
#include <cstdlib>
#include <random>
#include <thread>
#include <chrono>

constexpr int LZ4_BLOCKSIZE = 1024 * 1024;  // 1 MB

/*!
  Returns a global pointer referring to the unique application object.
  \sa TWebApplication
*/
TWebApplication *Tf::app() noexcept
{
    return static_cast<TWebApplication *>(qApp);
}

/*!
  Returns a global pointer referring to the unique application settings object,
  which has the settings in the application.ini.
  \sa TAppSettings
*/
TAppSettings *Tf::appSettings() noexcept
{
    return TAppSettings::instance();
}

/*!
  Returns the settings of the config file \a configName, i.e.\
  config/\a configName.ini or config/\a configName.json, as a map.

  \code
  // config/myapp.ini:
  //   [Mail]
  //   Admin=admin@example.com
  QString admin = Tf::conf("myapp").value("Mail/Admin").toString();
  \endcode

  The file is cached at the first time, so the application must be restarted to
  reflect changes to it. If the file doesn't exist, returns an empty map.
*/
const QVariantMap &Tf::conf(const QString &configName) noexcept
{
    return Tf::app()->getConfig(configName);
}

/*!
  Causes the current thread to sleep for \a msecs milliseconds.
*/
void Tf::msleep(int64_t msecs) noexcept
{
    std::this_thread::sleep_for(std::chrono::milliseconds(msecs));
}

namespace {
std::random_device randev;
std::mt19937 mt(randev());
QMutex mtmtx;
std::mt19937_64 mt64(randev());
QMutex mt64mtx;
}

/*!
  Returns a 32-bit random number. This function is thread-safe.

  \warning The random numbers are not cryptographically secure. Don't use them
  for secrets such as passwords and tokens.
*/
uint32_t Tf::rand32_r() noexcept
{
    mtmtx.lock();
    uint32_t ret = mt();
    mtmtx.unlock();
    return ret;
}


/*!
  Returns a 64-bit random number. This function is thread-safe.

  \warning The random numbers are not cryptographically secure.
*/
uint64_t Tf::rand64_r() noexcept
{
    mt64mtx.lock();
    uint64_t ret = mt64();
    mt64mtx.unlock();
    return ret;
}

/*!
  Returns a random number in the range from \a min to \a max, both inclusive.
  This function is thread-safe.

  \warning The random numbers are not cryptographically secure.
*/
uint64_t Tf::random(uint64_t min, uint64_t max) noexcept
{
    std::uniform_int_distribution<uint64_t> uniform(min, max);
    mt64mtx.lock();
    uint64_t ret = uniform(mt64);
    mt64mtx.unlock();
    return ret;
}

/*!
  Returns a random number in the range from 0 to \a max, both inclusive.
*/
uint64_t Tf::random(uint64_t max) noexcept
{
    return random(0, max);
}


/*!
  Returns the cache of the current thread.

  \code
  QByteArray html = Tf::cache()->get("top");
  if (html.isEmpty()) {
      html = createHtml();
      Tf::cache()->set("top", html, 60);  // for 60 seconds
  }
  \endcode

  The settings \a Cache.SettingsFile and \a Cache.Backend in the application.ini
  are required.
  \sa TCache
*/
TCache *Tf::cache() noexcept
{
    return Tf::currentDatabaseContext()->cache();
}


/*!
  Returns the controller being executed in the current thread. It can be used in
  the models and the helpers during an action.
*/
TAbstractController *Tf::currentController()
{
    switch (Tf::app()->multiProcessingModule()) {
    case TWebApplication::MultiProcessingModule::Thread: {
        TActionThread *context = dynamic_cast<TActionThread *>(QThread::currentThread());
        if (context) [[likely]] {
            return context->currentController();
        }
        break; }

    case TWebApplication::MultiProcessingModule::Epoll:
#ifdef Q_OS_LINUX
        return TMultiplexingServer::instance()->currentController();
#else
        tFatal("Unsupported MPM: epoll");
#endif
        break;

    case TWebApplication::MultiProcessingModule::Uring: {
#ifdef Q_OS_LINUX
        if (auto context = TActionContext::currentActionContext(); context) {
            return context->currentController();
        }
#else
        tFatal("Unsupported MPM: uring");
#endif
        break; }

    default:
        break;
    }

    throw RuntimeException("Can not cast the current thread", __FILE__, __LINE__);
}


/*!
  Returns the database context of the current thread, which is available in
  actions, WebSocket handlers, jobs of TJobScheduler and TF_CLI_MAIN().
  \sa TDatabaseContext
*/
TDatabaseContext *Tf::currentDatabaseContext()
{
    switch (Tf::app()->multiProcessingModule()) {
    case TWebApplication::MultiProcessingModule::Thread:
        if (auto context = TDatabaseContext::currentDatabaseContext(); context) {
            return context;
        }

        if (auto context = dynamic_cast<TDatabaseContext *>(QThread::currentThread()); context) {
            return context;
        }
        break;

    case TWebApplication::MultiProcessingModule::Epoll:
#ifdef Q_OS_LINUX
        if (auto context = TMultiplexingServer::instance()->currentWorker(); context) {
            return context;
        }
#else
        tFatal("Unsupported MPM: epoll");
#endif
        break;

    case TWebApplication::MultiProcessingModule::Uring:
#ifdef Q_OS_LINUX
        if (auto context = dynamic_cast<TDatabaseContext *>(TActionContext::currentActionContext()); context) {
            return context;
        }

        if (auto context = TDatabaseContext::currentDatabaseContext(); context) {
            return context;
        }
#else
        tFatal("Unsupported MPM: uring");
#endif
        break;

    default:
        tFatal("Unsupported MPM");
        break;
    }

    if (auto context = Tf::app()->mainDatabaseContext(); context) {
        return context;
    }

    throw RuntimeException("Can not cast the current thread", __FILE__, __LINE__);
}


/*!
  Returns the SQL database of the \a id in the current database context.
  \sa TSqlQuery
*/
TSqlDatabase &Tf::currentSqlDatabase(int id) noexcept
{
    return currentDatabaseContext()->getSqlDatabase(id);
}


/*!
  Returns the factories of the controllers and the views. Internal use only.
  \sa T_DEFINE_CONTROLLER()
*/
QMap<QByteArray, std::function<QObject *()>> *Tf::objectFactories() noexcept
{
    static QMap<QByteArray, std::function<QObject *()>> objectFactoryMap;
    return &objectFactoryMap;
}


/*!
  Compresses the first \a nbytes bytes of the \a data by LZ4 and returns the
  compressed data. The larger the \a compressionLevel is, the faster the
  compression is and the larger the compressed data is. If an error occurs,
  returns an empty byte array.

  The data is in a format of its own, i.e.\ a sequence of LZ4 blocks with their
  lengths, which only lz4Uncompress() can read, not the lz4 command.
*/
QByteArray Tf::lz4Compress(const char *data, int nbytes, int compressionLevel) noexcept
{
    // internal compress function
    auto compress = [](const char *src, int srclen, int level, QByteArray &buffer) {
        const int bufsize = LZ4_compressBound(srclen);
        buffer.reserve(bufsize);

        if (srclen > 0) {
            int rv = LZ4_compress_fast(src, buffer.data(), srclen, bufsize, level);
            if (rv > 0) {
                buffer.resize(rv);
            } else {
                Tf::error("LZ4 compression error: {}", rv);
                buffer.clear();
            }
        } else {
            buffer.resize(0);
        }
    };

    QByteArray ret;
    int rsvsize = LZ4_compressBound(nbytes);
    if (rsvsize < 1) {
        return ret;
    }

    ret.reserve(rsvsize);
    QDataStream dsout(&ret, QIODevice::WriteOnly);
    dsout.setByteOrder(QDataStream::LittleEndian);
    QByteArray buffer;
    int readlen = 0;

    while (readlen < nbytes) {
        int datalen = std::min(nbytes - readlen, LZ4_BLOCKSIZE);
        compress(data + readlen, datalen, compressionLevel, buffer);
        readlen += datalen;

        if (buffer.isEmpty()) {
            ret.clear();
            break;
        } else {
            dsout << (int)buffer.length();
            dsout.writeRawData(buffer.data(), buffer.length());
        }
    }

    return ret;
}


/*!
  This is an overloaded function.
*/
QByteArray Tf::lz4Compress(const QByteArray &data, int compressionLevel) noexcept
{
    return Tf::lz4Compress(data.data(), data.length(), compressionLevel);
}


/*!
  Uncompresses the first \a nbytes bytes of the \a data compressed by
  lz4Compress(). If an error occurs, returns an empty byte array.
*/
QByteArray Tf::lz4Uncompress(const char *data, int nbytes) noexcept
{
    QByteArray ret;
    QBuffer srcbuf;
    const int CompressBoundSize = LZ4_compressBound(LZ4_BLOCKSIZE);

    srcbuf.setData(data, nbytes);
    srcbuf.open(QIODevice::ReadOnly);
    QDataStream dsin(&srcbuf);
    dsin.setByteOrder(QDataStream::LittleEndian);

    QByteArray buffer;
    buffer.reserve(LZ4_BLOCKSIZE);

    int readlen = 0;
    while (readlen < nbytes) {
        int srclen;
        dsin >> srclen;
        readlen += sizeof(srclen);

        if (srclen <= 0 || srclen > CompressBoundSize) {
            Tf::error("LZ4 uncompression format error");
            ret.clear();
            break;
        }

        int rv = LZ4_decompress_safe(data + readlen, buffer.data(), srclen, LZ4_BLOCKSIZE);
        dsin.skipRawData(srclen);
        readlen += srclen;

        if (rv > 0) {
            buffer.resize(rv);
            ret += buffer;
        } else {
            Tf::error("LZ4 uncompression error: {}", rv);
            ret.clear();
            break;
        }
    }
    return ret;
}


/*!
  This is an overloaded function.
*/
QByteArray Tf::lz4Uncompress(const QByteArray &data) noexcept
{
    return Tf::lz4Uncompress(data.data(), data.length());
}


/*!
  Returns the current time in milliseconds since 1970-01-01T00:00:00 UTC.
*/
int64_t Tf::getMSecsSinceEpoch()
{
    auto p = std::chrono::system_clock::now();  // epoch of system_clock
    return std::chrono::duration_cast<std::chrono::milliseconds>(p.time_since_epoch()).count();
}


/*!
  Returns the value of the setting \a ApplicationAbortOnFatal in the
  application.ini. Internal use only.
*/
bool getAbortOnFatalFlag()
{
    static bool ret = Tf::appSettings()->value(Tf::ApplicationAbortOnFatal).toBool();
    return ret;
}


/*!
  \def T_EXPORT(VAR)
  The same as texport(VAR).
*/

/*!
  \def texport(VAR)
  Exports the current value of the local variable \a VAR of the controller to the
  view, where it is accessed by the same name.

  \code
  void BlogController::show(const QString &id)
  {
      auto blog = Blog::get(id.toInt());
      texport(blog);
      render();
  }
  \endcode

  In the view:

  \verbatim
  <%#include "blog.h" %>
  <% tfetch(Blog, blog); %>
  <h1><%= blog.title() %></h1>
  \endverbatim

  The type must be known to QVariant; Q_DECLARE_METATYPE() is written in the
  models generated by tspawn. If a variable of the same name has already been
  exported, it is overwritten.
  \sa tfetch(TYPE,VAR), texportUnless(VAR), TAbstractController::exportVariant()
*/

/*!
  \def T_EXPORT_UNLESS(VAR)
  The same as texportUnless(VAR).
*/

/*!
  \def texportUnless(VAR)
  Exports the current value of the local variable \a VAR of the controller to the
  view only if a variable of the same name isn't exported yet.
  \sa texport(VAR)
*/

/*!
  \def T_FETCH(TYPE,VAR)
  The same as tfetch(TYPE,VAR).
*/

/*!
  \def tfetch(TYPE,VAR)
  Creates a local variable \a VAR of the \a TYPE in the view with the value
  exported by the controller. If no such variable is exported, or if it can't be
  converted to the \a TYPE, the value is a default-constructed one.
  \sa texport(VAR), tfetchv(TYPE,VAR,DEFAULT)
*/

/*!
  \def T_FETCH_V(TYPE,VAR,DEFAULT)
  The same as tfetchv(TYPE,VAR,DEFAULT).
*/

/*!
  \def tfetchv(TYPE,VAR,DEFAULT)
  Creates a local variable \a VAR of the \a TYPE in the view with the value
  exported by the controller. If no such variable is exported, the value is
  \a DEFAULT.
  \sa tfetch(TYPE,VAR)
*/

/*!
  \def T_EHEX(VAR)
  The same as tehex(VAR).
*/

/*!
  \def tehex(VAR)
  Outputs the exported variable \a VAR in the view with HTML escaping, without
  fetching it. JSON values and QVariantMap are output as JSON. It is the same as
  <%=$ VAR %> in ERB.
  \sa techoex(VAR), tehexv(VAR,DEFAULT)
*/

/*!
  \def T_EHEX_V(VAR,DEFAULT)
  The same as tehexv(VAR,DEFAULT).
*/

/*!
  \def tehexv(VAR,DEFAULT)
  Outputs the exported variable \a VAR in the view with HTML escaping. If it is
  null or isn't exported, outputs \a DEFAULT.
  \sa tehex(VAR)
*/

/*!
  \def T_EHEX2(VAR,DEFAULT)
  The same as tehexv(VAR,DEFAULT).
*/

/*!
  \def tehex2(VAR,DEFAULT)
  The same as tehexv(VAR,DEFAULT).
*/

/*!
  \def T_ECHOEX(VAR)
  The same as techoex(VAR).
*/

/*!
  \def techoex(VAR)
  Outputs the exported variable \a VAR in the view \b without HTML escaping. It is
  the same as <%==$ VAR %> in ERB.

  \warning Don't use this for values entered by users, which causes cross-site
  scripting. Use tehex() for them.
  \sa tehex(VAR)
*/

/*!
  \def T_ECHOEX_V(VAR,DEFAULT)
  The same as techoexv(VAR,DEFAULT).
*/

/*!
  \def techoexv(VAR,DEFAULT)
  Outputs the exported variable \a VAR in the view \b without HTML escaping. If it
  is null or isn't exported, outputs \a DEFAULT.
  \sa techoex(VAR)
*/

/*!
  \def T_ECHOEX2(VAR,DEFAULT)
  The same as techoexv(VAR,DEFAULT).
*/

/*!
  \def techoex2(VAR,DEFAULT)
  The same as techoexv(VAR,DEFAULT).
*/

/*!
  \def T_FLASH(VAR)
  The same as tflash(VAR).
*/

/*!
  \def tflash(VAR)
  Stores the current value of the local variable \a VAR of the controller in the
  session as a flash message, which is exported to the view of the next request.
  Use it before redirect().

  \code
  QString notice = "Created successfully.";
  tflash(notice);
  redirect(urla("show", blog.id()));
  \endcode
  \sa TActionController::setFlash()
*/

/*!
  \def T_VARIANT(VAR)
  Returns the exported variable \a VAR as a QString in the view.
  \sa TActionView::variant()
*/

/*!
  \def T_DEFINE_CONTROLLER(TYPE)
  Registers the class \a TYPE of a controller or a WebSocket endpoint, so that
  requests are dispatched to it. It must be written at the end of the .cpp file of
  the class.
*/

/*!
  \def T_DEFINE_VIEW(TYPE)
  Registers the class \a TYPE of a view. It is written in the code generated by
  tmake.
*/

/*!
  \def T_DEFINE_TYPE(TYPE)
  Registers the class \a TYPE to the object factories. Internal use only.
  \sa Tf::objectFactories()
*/

/*!
  \def T_DEFINE_PROPERTY(TYPE,PROPERTY)
  Defines the setter and the getter of the \a PROPERTY of the \a TYPE, used by
  Q_PROPERTY in the classes of objects generated by tspawn.
*/

/*!
  \def T_REGISTER_STREAM_OPERATORS(TYPE)
  Does nothing. This is left for compatibility with Qt 5.
*/
