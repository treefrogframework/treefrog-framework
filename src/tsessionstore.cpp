/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TAppSettings>
#include <TSessionStore>


/*!
  Returns the lifetime of sessions in seconds, which is specified by the option
  Session.GcMaxLifeTime in application.ini.
*/
int64_t TSessionStore::lifeTimeSecs()
{
    static int64_t lifetime = []() {
        int64_t time = Tf::appSettings()->value(Tf::SessionGcMaxLifeTime).toLongLong();
        return time;
    }();
    return lifetime;
}


/*!
  \class TSessionStore
  \brief The TSessionStore class is the abstract base class of session stores.

  To add an original session store, implement a subclass of this class and make
  it a plugin by TSessionStorePlugin. The store to be used is specified by the
  option Session.StoreType in application.ini.
  \sa TSession
*/


/*!
  \fn TSession TSessionStore::find(const QByteArray &id)
  Must be implemented to return the session with the ID \a id. If there is no
  such session or it has expired, an empty session must be returned.
*/

/*!
  \fn bool TSessionStore::store(TSession &session)
  Must be implemented to store the \a session. Returns true if successful;
  otherwise returns false.
*/

/*!
  \fn int TSessionStore::gc(const QDateTime &expire)
  Must be implemented to remove all sessions that were updated before the
  \a expire. Returns the number of the removed sessions.
*/

/*!
  \fn bool TSessionStore::remove(const QByteArray &id)
  Must be implemented to remove the session with the ID \a id. Returns true if
  successful; otherwise returns false.
*/
