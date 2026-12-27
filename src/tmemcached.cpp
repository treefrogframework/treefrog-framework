/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tmemcacheddriver.h"
#include "tsystemglobal.h"
#include <TActionContext>
#include <TMemcached>

/*!
  \class TMemcached
  \brief The TMemcached class provides a means of operating a memcached system.

  To use this class, set the option MemcachedSettingsFile in config/application.ini
  and edit config/memcached.ini.

  application.ini:
  \code
    MemcachedSettingsFile=memcached.ini
  \endcode

  memcached.ini:
  \code
    HostName=localhost
    Port=11211
  \endcode

  \code
  TMemcached memcached;
  memcached.set("key", "value", 60);     // expires after 60 seconds
  QByteArray value = memcached.get("key");
  \endcode

  A key must be 250 bytes or less without whitespaces, control characters and
  non-ASCII characters. The argument \a seconds of the functions is the expiration
  time; 0 means no expiration, and a value greater than 30 days (2592000) is regarded
  by memcached as a Unix time.
  <a href="https://github.com/memcached/memcached/wiki">See also memcached documentation.</a>
*/

namespace {

constexpr int MAX_KEY_LENGTH = 250;

inline bool containsWhiteSpace(const QByteArray &string)
{
    for (char c : string) {
        if (c <= ' ' || c >= 0x7F) {
            return true;
        }
    }
    return false;
}

}

/*!
  Constructs a TMemcached object, using the connection of the current context.
*/
TMemcached::TMemcached() :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Memcached))
{
}

/*!
  Constructs a TMemcached object for the \a engine. Internal use only.
*/
TMemcached::TMemcached(Tf::KvsEngine engine) :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(engine))
{
}


/*!
  Returns the value of the \a key. If the \a key doesn't exist, an empty array is
  returned. If \a flags is not null, the flags stored with the value are set to it.
*/
QByteArray TMemcached::get(const QByteArray &key, uint *flags)
{
    QByteArray res = requestLine("get", key, QByteArray(), false);
    //tSystemDebug("TMemcached::get: {}", res.data());

    int bytes = 0;
    int pos = 0;
    int to = res.indexOf(Tf::CRLF, pos);
    if (to > 0) {
        QByteArray line = res.mid(pos, to - pos);  // First line
        pos = to + 2;

        auto strs = line.split(' ');
        if (flags) {
            *flags = strs.value(2).toUInt();  // flags
        }
        bytes = strs.value(3).toInt();  // bytes
        res = res.remove(0, pos);
    }
    res.resize(bytes);
    return res;
}


/*!
  Returns the value of the \a key as a number. If the \a key doesn't exist or the
  value isn't a number, 0 is returned and \a ok is set to false if it is not null.
*/
int64_t TMemcached::getNumber(const QByteArray &key, bool *ok, uint *flags)
{
    QByteArray res = get(key, flags);

    if (ok) {
        *ok = false;
    }

    if (res.isEmpty()) {
        return 0;
    }

    return res.toLongLong(ok);
}


/*!
  Stores the \a value of the \a key, which expires after \a seconds, with the
  \a flags, an arbitrary number. If the \a key exists, it is overwritten. Returns
  true if successful; otherwise returns false.
*/
bool TMemcached::set(const QByteArray &key, const QByteArray &value, int seconds, uint flags)
{
    QByteArray res = request("set", key, value, flags, seconds, false);
    return res.startsWith("STORED");
}


/*!
  This is an overloaded function. The \a value is stored as a decimal string, for
  which incr() and decr() can be used.
*/
bool TMemcached::set(const QByteArray &key, int64_t value, int seconds, uint flags)
{
    return set(key, QByteArray::number((qlonglong)value), seconds, flags);
}


/*!
  Stores the \a value only if the \a key doesn't exist. Returns true if it was
  stored; otherwise returns false.
  \sa set()
*/
bool TMemcached::add(const QByteArray &key, const QByteArray &value, int seconds, uint flags)
{
    QByteArray res = request("add", key, value, flags, seconds, false);
    return res.startsWith("STORED");
}


/*!
  This is an overloaded function.
*/
bool TMemcached::add(const QByteArray &key, int64_t value, int seconds, uint flags)
{
    return add(key, QByteArray::number((qlonglong)value), seconds, flags);

}


/*!
  Stores the \a value only if the \a key exists. Returns true if it was stored;
  otherwise returns false.
  \sa set()
*/
bool TMemcached::replace(const QByteArray &key, const QByteArray &value, int seconds, uint flags)
{
    QByteArray res = request("replace", key, value, flags, seconds, false);
    return res.startsWith("STORED");
}


/*!
  This is an overloaded function.
*/
bool TMemcached::replace(const QByteArray &key, int64_t value, int seconds, uint flags)
{
    return replace(key, QByteArray::number((qlonglong)value), seconds, flags);
}


/*!
  Appends the \a value to the existing one of the \a key. Returns false if the
  \a key doesn't exist. The arguments \a seconds and \a flags are ignored by
  memcached.
*/
bool TMemcached::append(const QByteArray &key, const QByteArray &value, int seconds, uint flags)
{
    QByteArray res = request("append", key, value, flags, seconds, false);
    return res.startsWith("STORED");
}


/*!
  Prepends the \a value to the existing one of the \a key. Returns false if the
  \a key doesn't exist. The arguments \a seconds and \a flags are ignored by
  memcached.
*/
bool TMemcached::prepend(const QByteArray &key, const QByteArray &value, int seconds, uint flags)
{
    QByteArray res = request("prepend", key, value, flags, seconds, false);
    return res.startsWith("STORED");
}


/*!
  Removes the \a key. Returns true if it was removed, or false if it doesn't exist.
*/
bool TMemcached::remove(const QByteArray &key)
{
    QByteArray res = requestLine("delete", key, QByteArray(), false);
    return res.startsWith("DELETED");
}


/*!
  Increments the number of the \a key by the \a value and returns the new one. If the
  \a key doesn't exist or the stored value isn't a number, 0 is returned and \a ok is
  set to false if it is not null.
*/
uint64_t TMemcached::incr(const QByteArray &key, uint64_t value, bool *ok)
{
    QByteArray res = requestLine("incr", key, QByteArray::number((qulonglong)value), false);
    if (res.startsWith("NOT_FOUND")) {
        if (ok) {
            *ok = false;
        }
        return 0;
    }
    return res.toULongLong(ok);
}


/*!
  Decrements the number of the \a key by the \a value and returns the new one, which
  doesn't become less than 0. If the \a key doesn't exist or the stored value isn't a
  number, 0 is returned and \a ok is set to false if it is not null.
*/
uint64_t TMemcached::decr(const QByteArray &key, uint64_t value, bool *ok)
{
    QByteArray res = requestLine("decr", key, QByteArray::number((qulonglong)value), false);
    if (res.startsWith("NOT_FOUND")) {
        if (ok) {
            *ok = false;
        }
        return 0;
    }
    return res.toULongLong(ok);
}


/*!
  Invalidates all items of the server. Returns true if successful; otherwise
  returns false.
*/
bool TMemcached::flushAll()
{
    QByteArray res = requestLine("flush_all", QByteArray(), QByteArray(), false);
    return res.startsWith("OK");
}


/*!
  Returns the version of the server.
*/
QByteArray TMemcached::version()
{
    QByteArray res = requestLine("version", QByteArray(), QByteArray(), false);
    int idx = res.indexOf(' ');
    return res.mid(idx + 1).trimmed();
}


/*!
  Sends a storage command and returns the response. Internal use only.
*/
QByteArray TMemcached::request(const QByteArray &command, const QByteArray &key, const QByteArray &value, uint flags, int exptime, bool noreply)
{
    QByteArray message;
    message.reserve(key.length() + value.length() + 32);

    if (key.isEmpty() || key.length() > MAX_KEY_LENGTH || containsWhiteSpace(key)) {
        Tf::error("Value error, key: {}", key.data());
        return QByteArray();
    }

    if (!isOpen()) {
        tSystemError("Not open memcached  [{}:{}]", __FILE__, __LINE__);
        return QByteArray();
    }

    message += command;
    message += " ";
    message += key;
    message += " ";
    message += QByteArray::number(flags);
    message += " ";
    message += QByteArray::number(exptime);  // Expires immediately if negative
    message += " ";
    message += QByteArray::number(value.length());
    if (noreply) {
        message += " ";
        message += "noreply";
    }
    message += Tf::CRLF;
    message += value;
    message += Tf::CRLF;
    //tSystemDebug("memcached message: {}", message.data());

    int timeout = (noreply) ? 0 : 5000;
    return driver()->request(message, timeout);
}

// Requests command in single line. For incr or decr.
/*!
  Sends a command of one line and returns the response. Internal use only.
*/
QByteArray TMemcached::requestLine(const QByteArray &command, const QByteArray &key, const QByteArray &value, bool noreply)
{
    QByteArray message;
    message.reserve(key.length() + value.length() + 24);

    if (key.length() > MAX_KEY_LENGTH || containsWhiteSpace(key) || containsWhiteSpace(value)) {
        Tf::error("Key or value error, key:{} value:{}", key.data(), value.data());
        return QByteArray();
    }

    if (!isOpen()) {
        tSystemError("Not open memcached  [{}:{}]", __FILE__, __LINE__);
        return QByteArray();
    }

    message += command;
    if (!key.isEmpty()) {
        message += " ";
        message += key;
    }
    if (!value.isEmpty()) {
        message += " ";
        message += value;
    }
    if (noreply) {
        message += " ";
        message += "noreply";
    }
    message += Tf::CRLF;
    //tSystemDebug("memcached message: {}", message.data());

    int timeout = (noreply) ? 0 : 5000;
    return driver()->request(message, timeout);
}


/*!
  Returns the Memcached driver associated with the TMemcached object.
*/
TMemcachedDriver *TMemcached::driver()
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TMemcachedDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    TMemcachedDriver *driver = dynamic_cast<TMemcachedDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns the Memcached driver associated with the TMemcached object.
*/
const TMemcachedDriver *TMemcached::driver() const
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TMemcachedDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    const TMemcachedDriver *driver = dynamic_cast<const TMemcachedDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns true if the Memcached connection is open; otherwise
  returns false.
 */
bool TMemcached::isOpen() const
{
    return (driver()) ? driver()->isOpen() : false;
}
