/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsessioncookiestore.h"
#include <TAppSettings>
#include <TSystemGlobal>
#include <QByteArray>
#include <QDataStream>
#include <QDateTime>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <algorithm>

/*!
  \class TSessionCookieStore
  \brief The TSessionCookieStore class stores HTTP sessions into a cookie.

  The value of the cookie is "data_time_digest": the compressed data in Base64,
  the time when it was stored in seconds since the epoch, and the HMAC of both
  with Session.Secret as the key. Users can read the data but can't change them.

  A session expires if it isn't stored again within Session.GcMaxLifeTime
  seconds; it never expires if the setting is 0 or less. As the server doesn't
  keep the sessions, it can't revoke a cookie before that: a copy of the cookie
  is still valid after the user logged out.
*/

// Browsers ignore a cookie whose name and value are larger than this
constexpr int MAX_COOKIE_SIZE = 4096;


static const QByteArray &sessionSecret()
{
    static const QByteArray secret = []() {
        QByteArray key = Tf::appSettings()->value(Tf::SessionSecret).toByteArray().trimmed();
        if (key.isEmpty()) {
            tSystemError("Session.Secret is empty in application.ini. Sessions can't be stored into cookies.");
        }
        return key;
    }();
    return secret;
}


static QByteArray createDigest(const QByteArray &data)
{
    return QMessageAuthenticationCode::hash(data, sessionSecret(), QCryptographicHash::Sha3_256).toBase64();
}


/*!
  Stores the \a session into its ID, which becomes the value of the cookie.
  Returns false if the session has an object that can't be serialized, if it is
  too large for a cookie or if Session.Secret is empty.
*/
bool TSessionCookieStore::store(TSession &session)
{
    if (session.isEmpty()) {
        session._sessionId = "";
        return true;
    }

    if (sessionSecret().isEmpty()) {
        return false;  // anyone could create a session
    }

#ifndef TF_NO_DEBUG
    {
        QByteArray badummy;
        QDataStream dsdmy(&badummy, QIODevice::ReadWrite);
        dsdmy << *static_cast<const QVariantMap *>(&session);

        TSession dummy;
        dsdmy.device()->seek(0);
        dsdmy >> *static_cast<QVariantMap *>(&dummy);
        if (dsdmy.status() != QDataStream::Ok) {
            tSystemError("Failed to store a session into the cookie store. Must set objects that can be serialized.");
        }
    }
#endif

    QByteArray ba;
    QDataStream ds(&ba, QIODevice::WriteOnly);
    ds << *static_cast<const QVariantMap *>(&session);
    if (ds.status() != QDataStream::Ok) {
        tSystemError("Failed to store session. Must set objects that can be serialized.");
        return false;
    }

    ba = Tf::lz4Compress(ba).toBase64() + "_" + QByteArray::number(QDateTime::currentSecsSinceEpoch());
    ba += "_" + createDigest(ba);

    const int size = TSession::sessionName().length() + 1 + ba.length();
    if (size > MAX_COOKIE_SIZE) {
        tSystemError("Failed to store session. Too large for a cookie: {} bytes (max {}). Use another Session.StoreType.", size, MAX_COOKIE_SIZE);
        return false;
    }

    session._sessionId = ba;
    return true;
}


/*!
  Returns the session of the cookie value \a id. If it was tampered with or has
  expired, returns an empty session without ID.
*/
TSession TSessionCookieStore::find(const QByteArray &id)
{
    const QByteArrayList parts = id.split('_');
    if (parts.count() != 3 || sessionSecret().isEmpty()) {
        return TSession();
    }

    // Compares all the characters, so that the time doesn't tell how many of them are correct
    const QByteArray digest = createDigest(parts[0] + "_" + parts[1]);
    int diff = digest.length() ^ parts[2].length();
    for (int i = 0; i < std::min(digest.length(), parts[2].length()); ++i) {
        diff |= digest[i] ^ parts[2][i];
    }
    if (diff) {
        tSystemWarn("Recieved a tampered cookie or that of other web application.");
        return TSession();
    }

    bool ok = false;
    const qint64 storedTime = parts[1].toLongLong(&ok);
    if (!ok || (lifeTimeSecs() > 0 && QDateTime::currentSecsSinceEpoch() - storedTime > lifeTimeSecs())) {
        tSystemDebug("Cookie session expired");
        return TSession();
    }

    TSession session(id);
    const QByteArray ba = Tf::lz4Uncompress(QByteArray::fromBase64(parts[0]));
    QDataStream ds(ba);
    ds >> *static_cast<QVariantMap *>(&session);

    if (ds.status() != QDataStream::Ok) {
        tSystemError("Failed to load a session from the cookie store.");
        session.reset();
    }
    return session;
}


bool TSessionCookieStore::remove(const QByteArray &)
{
    return true;
}


int TSessionCookieStore::gc(const QDateTime &)
{
    return 0;
}
