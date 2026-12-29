/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsessionfilestore.h"
#include "tfcore.h"
#include "tsystemglobal.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QReadWriteLock>
#include <TWebApplication>
#include <algorithm>

constexpr auto SESSION_DIR_NAME = "session";

constexpr int SESSION_ID_LENGTH = 32;

static QReadWriteLock rwLock(QReadWriteLock::Recursive);  // Global read-write lock


// The ID comes from a cookie, that is, from the client, and becomes a file name.
// Accepts only the format of TSessionManager::generateId(), so that the ID can't
// point to a file outside the session directory.
static bool isValidId(const QByteArray &id)
{
    if (id.length() != SESSION_ID_LENGTH) {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

/*!
  \class TSessionFileStore
  \brief The TSessionFileStore class stores HTTP sessions to files.

  A session is stored in a file whose name is the session ID, in the directory
  sessionDirPath(). Only IDs in the format of TSessionManager::generateId(), 32
  hexadecimal digits in lower case, are accepted, because an ID sent by a client
  could otherwise point to another file.
*/

/*!
  Stores the \a session to a file. Returns false if it fails or if the ID of the
  session is invalid.
*/
bool TSessionFileStore::store(TSession &session)
{
    if (!isValidId(session.id())) {
        tSystemError("Failed to store session. Invalid session ID.");
        return false;
    }

    QDir dir(sessionDirPath());
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    bool res = false;
    QWriteLocker locker(&rwLock);  // lock for threads
    QFile file(sessionDirPath() + session.id());

    if (file.open(QIODevice::ReadWrite)) {
        auto reslock = tf_lockfile(file.handle(), true, true);  // blocking flock for processes
        int err = errno;
        if (reslock < 0) {
            tSystemWarn("flock error  errno:{}", err);
        }

        QByteArray buffer;
        QDataStream dsbuf(&buffer, QIODevice::WriteOnly);
        dsbuf << *static_cast<const QVariantMap *>(&session);
        buffer = Tf::lz4Compress(buffer);  // compress

        file.resize(0);  // truncate
        QDataStream ds(&file);
        ds << buffer;
        file.close();

        res = (ds.status() == QDataStream::Ok);
        if (!res) {
            tSystemError("Failed to store session. Must set objects that can be serialized.");
        }
    }
    return res;
}


/*!
  Returns the session with the ID \a id. If there is no such session, it has
  expired or the ID is invalid, returns an empty session without ID.
*/
TSession TSessionFileStore::find(const QByteArray &id)
{
    if (!isValidId(id)) {
        tSystemWarn("Invalid session ID, ignored.  length:{}", (qint64)id.length());
        return TSession();
    }

    QFileInfo fi(sessionDirPath() + id);
    QDateTime modified = QDateTime::currentDateTime().addSecs(-lifeTimeSecs());

    if (fi.exists() && fi.lastModified() >= modified) {
        QReadLocker locker(&rwLock);  // lock for threads
        QFile file(fi.filePath());

        if (file.open(QIODevice::ReadOnly)) {
            auto reslock = tf_lockfile(file.handle(), false, true);  // blocking flock for processes
            int err = errno;
            if (reslock < 0) {
                tSystemWarn("flock error  errno:{}", err);
            }

            QDataStream ds(&file);
            QByteArray buffer;
            ds >> buffer;
            file.close();
            buffer = Tf::lz4Uncompress(buffer);
            TSession result(id);

            if (buffer.isEmpty()) {
                tSystemError("Failed to load a session from the file store.");
                return result;
            }

            QDataStream dsbuf(&buffer, QIODevice::ReadOnly);
            dsbuf >> *static_cast<QVariantMap *>(&result);

            if (ds.status() == QDataStream::Ok) {
                return result;
            } else {
                tSystemError("Failed to load a session from the file store.");
            }
        }
    }
    return TSession();
}


/*!
  Removes the file of the session with the ID \a id. Returns false if it doesn't
  exist or if the ID is invalid.
*/
bool TSessionFileStore::remove(const QByteArray &id)
{
    return isValidId(id) && QFile::remove(sessionDirPath() + id);
}


int TSessionFileStore::gc(const QDateTime &expire)
{
    int res = 0;
    QDir dir(sessionDirPath());
    if (dir.exists()) {
        const QList<QFileInfo> lst = dir.entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);
        for (auto &fi : lst) {
            if (fi.lastModified() < expire) {
                if (dir.remove(fi.fileName())) {
                    res++;
                }
            } else {
                break;
            }
        }
    }
    return res;
}


QString TSessionFileStore::sessionDirPath()
{
    static const QString path = Tf::app()->tmpPath() + QLatin1String(SESSION_DIR_NAME) + "/";
    return path;
}
