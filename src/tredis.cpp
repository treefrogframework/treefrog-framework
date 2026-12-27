/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tredisdriver.h"
#include <TActionContext>
#include <TRedis>

/*!
  \class TRedis
  \brief The TRedis class provides a means of operating a Redis system.

  To use this class, set the option RedisSettingsFile in config/application.ini and
  edit config/redis.ini.

  application.ini:
  \code
    RedisSettingsFile=redis.ini
  \endcode

  redis.ini:
  \code
    HostName=localhost
    Port=6379
    UserName=your_username
    Password=your_password
  \endcode

  \code
  TRedis redis;
  redis.setsEx("greeting", "Hello", 60);        // expires after 60 seconds
  QString str = redis.gets("greeting");

  redis.rpushs("list", {"a", "b", "c"});
  QStringList list = redis.lranges("list", 0, -1);
  \endcode

  The functions with 's' in their names, such as gets() and sets(), handle strings
  in UTF-8, and the others handle binaries. If the connection isn't open or an error
  occurs, false, 0 or an empty value is returned.
  <a href="https://redis.io/documentation">See also Redis documentation.</a>
*/

/*!
  Constructs a TRedis object, using the connection of the current context.
*/
TRedis::TRedis() :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Redis))
{
}

/*!
  Constructs a TRedis object for the \a engine. Internal use only.
*/
TRedis::TRedis(Tf::KvsEngine engine) :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(engine))
{
}

/*!
  Returns the Redis driver associated with the TRedis object.
*/
TRedisDriver *TRedis::driver()
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TRedisDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    TRedisDriver *driver = dynamic_cast<TRedisDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns the Redis driver associated with the TRedis object.
*/
const TRedisDriver *TRedis::driver() const
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TRedisDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    const TRedisDriver *driver = dynamic_cast<const TRedisDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns true if the Redis connection is open; otherwise
  returns false.
 */
bool TRedis::isOpen() const
{
    return (driver()) ? driver()->isOpen() : false;
}

/*!
  Returns true if the \a key exists; otherwise returns false.
 */
bool TRedis::exists(const QByteArray &key)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"EXISTS", key};
    bool res = driver()->request(command, resp);
    return (res && resp.value(0).toInt() == 1);
}

/*!
  Returns the value of the \a key. If the \a key doesn't exist, an empty array is
  returned.
  \sa gets()
*/
QByteArray TRedis::get(const QByteArray &key)
{
    if (!driver()) {
        return QByteArray();
    }

    QVariantList resp;
    QByteArrayList command = {"GET", key};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toByteArray() : QByteArray();
}

/*!
  Sets the \a key to the \a value without expiration. If the \a key already has a
  value, it is overwritten regardless of its type. Returns true if successful;
  otherwise returns false.
*/
bool TRedis::set(const QByteArray &key, const QByteArray &value)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"SET", key, value};
    return driver()->request(command, resp);
}

/*!
  Sets the \a key to the \a value, which expires after \a seconds. Returns true if
  successful; otherwise returns false.
*/
bool TRedis::setEx(const QByteArray &key, const QByteArray &value, int seconds)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"SETEX", key, QByteArray::number(seconds), value};
    return driver()->request(command, resp);
}

/*!
  Sets the \a key to the \a value only if the \a key doesn't exist. Returns true if
  it was set; otherwise returns false.
*/
bool TRedis::setNx(const QByteArray &key, const QByteArray &value)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"SETNX", key, value};
    bool res = driver()->request(command, resp);
    return (res && resp.value(0).toInt() == 1);
}

/*!
  Atomically sets the \a key to the \a value and returns the old value.
*/
QByteArray TRedis::getSet(const QByteArray &key, const QByteArray &value)
{
    if (!driver()) {
        return QByteArray();
    }

    QVariantList resp;
    QByteArrayList command = {"GETSET", key, value};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toByteArray() : QByteArray();
}

/*!
  Removes the \a key. Returns true if it was removed, or false if it doesn't exist.
*/
bool TRedis::del(const QByteArray &key)
{
    QByteArrayList keys = {key};
    int count = del(keys);
    return (count == 1);
}

/*!
  Removes the \a keys and returns the number of the removed ones.
*/
int TRedis::del(const QByteArrayList &keys)
{
    if (!driver()) {
        return 0;
    }

    QVariantList resp;
    QByteArrayList command = {"DEL"};
    command << keys;
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : 0;
}

/*!
  Inserts all the \a values at the tail of the list of the \a key. If the \a key
  doesn't exist, a list is created. Returns the length of the list after the
  operation.
*/
int TRedis::rpush(const QByteArray &key, const QByteArrayList &values)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"RPUSH", key};
    command << values;
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : 0;
}

/*!
  Inserts all the \a values at the head of the list of the \a key. As they are
  inserted one after the other, the last one becomes the first element. Returns the
  length of the list after the operation.
*/
int TRedis::lpush(const QByteArray &key, const QByteArrayList &values)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"LPUSH", key};
    command << values;
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : 0;
}

/*!
  Returns the elements from the index \a start to \a end, inclusive, of the list of
  the \a key. The indexes start at 0, and negative ones are the offsets from the
  tail; -1 is the last element.
*/
QByteArrayList TRedis::lrange(const QByteArray &key, int start, int end = -1)
{
    if (!driver()) {
        return QByteArrayList();
    }

    QByteArrayList ret;
    QVariantList resp;
    QByteArrayList command = {"LRANGE", key, QByteArray::number(start), QByteArray::number(end)};
    bool res = driver()->request(command, resp);
    if (res) {
        for (auto &var : (const QVariantList &)resp) {
            ret << var.toByteArray();
        }
    }
    return ret;
}

/*!
  Returns the element at the \a index of the list of the \a key. A negative index is
  the offset from the tail. If there is no such element, an empty array is returned.
*/
QByteArray TRedis::lindex(const QByteArray &key, int index)
{
    if (!driver()) {
        return QByteArray();
    }

    QVariantList resp;
    QByteArrayList command = {"LINDEX", key, QByteArray::number(index)};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toByteArray() : QByteArray();
}

/*!
  Returns the length of the list of the \a key, or -1 if an error occurs. If the
  \a key doesn't exist, 0 is returned.
*/
int TRedis::llen(const QByteArray &key)
{
    if (!driver()) {
        return -1;
    }

    QVariantList resp;
    QByteArrayList command = {"LLEN", key};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : -1;
}


/*!
  Converts the \a values to a list of byte arrays in UTF-8.
*/
QByteArrayList TRedis::toByteArrayList(const QStringList &values)
{
    QByteArrayList ret;
    for (auto &val : values) {
        ret << val.toUtf8();
    }
    return ret;
}


/*!
  Converts the \a values in UTF-8 to a list of strings.
*/
QStringList TRedis::toStringList(const QByteArrayList &values)
{
    QStringList ret;
    for (auto &val : values) {
        ret << QString::fromUtf8(val);
    }
    return ret;
}


/*!
  Sets the \a field in the hash of the \a key to the \a value. Returns true if the
  \a field was created. Note that false is returned if an existing field was
  overwritten, as well as if an error occurs.
*/
bool TRedis::hset(const QByteArray &key, const QByteArray &field, const QByteArray &value)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"HSET", key, field, value};
    bool res = driver()->request(command, resp);
    return (res && resp.value(0).toInt() == 1);
}


/*!
  Sets the \a field in the hash of the \a key to the \a value only if the \a field
  doesn't exist. Returns true if it was set; otherwise returns false.
*/
bool TRedis::hsetNx(const QByteArray &key, const QByteArray &field, const QByteArray &value)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"HSETNX", key, field, value};
    bool res = driver()->request(command, resp);
    return (res && resp.value(0).toInt() == 1);
}


/*!
  Returns the value of the \a field in the hash of the \a key. If there is no such
  field, an empty array is returned.
*/
QByteArray TRedis::hget(const QByteArray &key, const QByteArray &field)
{
    if (!driver()) {
        return QByteArray();
    }

    QVariantList resp;
    QByteArrayList command = {"HGET", key, field};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toByteArray() : QByteArray();
}


/*!
  Returns true if the \a field exists in the hash of the \a key; otherwise returns
  false.
*/
bool TRedis::hexists(const QByteArray &key, const QByteArray &field)
{
    if (!driver()) {
        return false;
    }

    QVariantList resp;
    QByteArrayList command = {"HEXISTS", key, field};
    bool res = driver()->request(command, resp);
    return (res && resp.value(0).toInt() == 1);
}


/*!
  Removes the \a field from the hash of the \a key. Returns true if it was removed;
  otherwise returns false.
*/
bool TRedis::hdel(const QByteArray &key, const QByteArray &field)
{
    QByteArrayList fields = {field};
    int count = hdel(key, fields);
    return (count == 1);
}


/*!
  Removes the \a fields from the hash of the \a key and returns the number of the
  removed ones.
*/
int TRedis::hdel(const QByteArray &key, const QByteArrayList &fields)
{
    if (!driver()) {
        return 0;
    }

    QVariantList resp;
    QByteArrayList command = {"HDEL", key};
    command << fields;
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : 0;
}


/*!
  Returns the number of the fields in the hash of the \a key, or -1 if an error
  occurs.
*/
int TRedis::hlen(const QByteArray &key)
{
    if (!driver()) {
        return -1;
    }

    QVariantList resp;
    QByteArrayList command = {"HLEN", key};
    bool res = driver()->request(command, resp);
    return (res) ? resp.value(0).toInt() : -1;
}


/*!
  Returns the list of the pairs of the field and the value in the hash of the
  \a key.
*/
QList<QPair<QByteArray, QByteArray>> TRedis::hgetAll(const QByteArray &key)
{
    QList<QPair<QByteArray, QByteArray>> ret;
    if (!driver()) {
        return ret;
    }

    QVariantList resp;
    QByteArrayList command = {"HGETALL", key};
    bool res = driver()->request(command, resp);
    if (res) {
        for (QListIterator<QVariant> it(resp); it.hasNext();) {
            QByteArray f = it.next().toByteArray();
            if (!it.hasNext()) {
                break;
            }
            QByteArray v = it.next().toByteArray();
            ret << qMakePair(f, v);
        }
    }
    return ret;
}


/*!
  Removes all keys of the current database.
*/
void TRedis::flushDb()
{
    if (!driver()) {
        return;
    }

    QVariantList resp;
    QByteArrayList command = {"FLUSHDB"};
    driver()->request(command, resp);
}

/*!
  \fn QString TRedis::gets(const QByteArray &key)
  Returns the string of the \a key. If the \a key doesn't exist, an empty string is
  returned.
*/

/*!
  \fn bool TRedis::sets(const QByteArray &key, const QString &value)
  Sets the \a key to the string \a value.
  \sa set()
*/

/*!
  \fn bool TRedis::setsEx(const QByteArray &key, const QString &value, int seconds)
  Sets the \a key to the string \a value, which expires after \a seconds.
  \sa setEx()
*/

/*!
  \fn QString TRedis::getsSets(const QByteArray &key, const QString &value)
  Atomically sets the \a key to the string \a value and returns the old string.
  \sa getSet()
*/

/*!
  \fn int TRedis::rpushs(const QByteArray &key, const QStringList &values)
  Inserts all the strings \a values at the tail of the list of the \a key.
  \sa rpush()
*/

/*!
  \fn int TRedis::lpushs(const QByteArray &key, const QStringList &values)
  Inserts all the strings \a values at the head of the list of the \a key.
  \sa lpush()
*/

/*!
  \fn QStringList TRedis::lranges(const QByteArray &key, int start, int end)
  Returns the strings from the index \a start to \a end, inclusive, of the list of
  the \a key.
  \sa lrange()
*/

/*!
  \fn QString TRedis::lindexs(const QByteArray &key, int index)
  Returns the string at the \a index of the list of the \a key.
  \sa lindex()
*/

/*!
  \fn bool TRedis::setsNx(const QByteArray &key, const QString &value)
  Sets the \a key to the string \a value only if the \a key doesn't exist.
  \sa setNx()
*/

/*!
  \fn bool TRedis::hsets(const QByteArray &key, const QByteArray &field, const QString &value)
  Sets the \a field in the hash of the \a key to the string \a value.
  \sa hset()
*/

/*!
  \fn bool TRedis::hsetsNx(const QByteArray &key, const QByteArray &field, const QString &value)
  Sets the \a field in the hash of the \a key to the string \a value only if the
  \a field doesn't exist.
  \sa hsetNx()
*/

/*!
  \fn QString TRedis::hgets(const QByteArray &key, const QByteArray &field)
  Returns the string of the \a field in the hash of the \a key.
  \sa hget()
*/
