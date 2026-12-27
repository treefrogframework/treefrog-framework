/* Copyright (c) 2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tcachefactory.h"
#include "tcachestore.h"
#include <TAppSettings>
#include <TCache>
#include <TWebApplication>

/*!
  \class TCache
  \brief The TCache class stores items in the cache, which is shared by all
  requests.

  Get the object by Tf::cache(). The backend, such as SQLite, Redis, memcached or
  the shared memory, is specified by the option Cache.Backend in application.ini
  and configured in cache.ini. If the cache is disabled, nothing is stored and
  empty values are returned.

  \code
  QByteArray html = Tf::cache()->get("top");
  if (html.isEmpty()) {
      html = generateTopPage();
      Tf::cache()->set("top", html, 60);  // for 60 seconds
  }
  \endcode

  To cache the whole response of an action, use
  TActionController::renderAndCache() and TActionController::renderOnCache().
  \sa Tf::cache()
*/

/*!
  Constructor. Use Tf::cache() to get the object.
*/
TCache::TCache()
{
    static int CacheGcProbability = TAppSettings::instance()->value(Tf::CacheGcProbability).toInt();
    _gcDivisor = CacheGcProbability;

    if (Tf::app()->cacheEnabled()) {
        _cache = TCacheFactory::create(Tf::app()->cacheBackend());
        if (_cache) {
            if (!_cache->open()) {
                tError() << "Failed to open cache. Check the settings of cache.ini.";
                TCacheFactory::destroy(Tf::app()->cacheBackend(), _cache);
                _cache = nullptr;
            }
        }
    } else {
        tWarn() << "Cache not available. Check the settings of application.ini such as 'Cache.SettingsFile' and 'Cache.Backend'.";
    }
}


/*!
  Destructor.
*/
TCache::~TCache()
{
    if (_cache) {
        _cache->close();
        TCacheFactory::destroy(Tf::app()->cacheBackend(), _cache);
    }
}


/*!
  Initializes the backend. Internal use only.
*/
void TCache::initialize()
{
    if (_cache) {
        _cache->init();
    }
}


/*!
  Cleans up the backend. Internal use only.
*/
void TCache::cleanup()
{
    if (_cache) {
        _cache->cleanup();
    }
}

/*!
  Stores the \a value of the \a key in the cache, which expires after \a seconds.
  If the \a key exists, it is overwritten. Returns true if successful; otherwise
  returns false.
*/
bool TCache::set(const QByteArray &key, const QByteArray &value, int seconds)
{
    bool ret = false;

    if (_cache) {
        if (compressionEnabled()) {
            ret = _cache->set(key, Tf::lz4Compress(value), seconds);
        } else {
            ret = _cache->set(key, value, seconds);
        }

        // GC
        if (_gcDivisor > 0 && Tf::random(1, _gcDivisor) == 1) {
            _cache->gc();
        }
    }
    return ret;
}

/*!
  Returns the value of the \a key. If there is no such item or it has expired, an
  empty array is returned.
*/
QByteArray TCache::get(const QByteArray &key)
{
    QByteArray value;

    if (_cache) {
        value = _cache->get(key);
        if (compressionEnabled()) {
            value = Tf::lz4Uncompress(value);
        }
    }
    return value;
}

/*!
  Removes the item of the \a key from the cache.
*/
void TCache::remove(const QByteArray &key)
{
    if (_cache) {
        _cache->remove(key);
    }
}

/*!
  Removes all items from the cache.
 */
void TCache::clear()
{
    if (_cache) {
        _cache->clear();
    }
}


/*!
  Returns true if the option Cache.EnableCompression is true in application.ini, in
  which case the values are compressed by LZ4.
*/
bool TCache::compressionEnabled()
{
    static bool compression = Tf::appSettings()->value(Tf::CacheEnableCompression).toBool();
    return compression;
}
