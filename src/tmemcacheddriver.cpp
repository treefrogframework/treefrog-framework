/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tmemcacheddriver.h"
#include "tsystemglobal.h"
#include <QElapsedTimer>


TMemcachedDriver::TMemcachedDriver() :
    TKvsDriver()
{
}


bool TMemcachedDriver::command(const QByteArray &cmd)
{
    QByteArray response;
    tSystemDebug("memcached command: {}", cmd.data());
    request(cmd, 0);
    return true;
}

/*!
  Sends the \a command over this connection, waiting for a reply up to \a msecs
  milliseconds and returns the reply. If \a msecs is 0, this function will return
  immediately.
*/
QByteArray TMemcachedDriver::request(const QByteArray &command, int msecs)
{
    if (Q_UNLIKELY(!isOpen())) {
        tSystemError("Not open memcached session  [{}:{}]", __FILE__, __LINE__);
        return QByteArray();
    }

    if (!writeCommand(command)) {
        tSystemError("memcached write error  [{}:{}]", __FILE__, __LINE__);
        close();
        return QByteArray();
    }

    if (msecs <= 0) {
        return QByteArray();
    }

    QByteArray reply;
    QElapsedTimer elapsed;
    elapsed.start();

    for (;;) {
        int ms = msecs - (int)elapsed.elapsed();
        QByteArray data = (ms > 0) ? readReply(ms) : QByteArray();
        if (data.isEmpty()) {
            tSystemError("memcached read error  received:{}  [{}:{}]", (qint64)reply.length(), __FILE__, __LINE__);
            break;
        }
        reply += data;

        int64_t len = replyLength(reply);
        if (len == reply.length()) {
            return reply;
        }

        if (len > 0 && len < reply.length()) {
            tSystemError("Invalid memcached reply  [{}:{}]", __FILE__, __LINE__);
            break;
        }
        // Reads the rest
    }

    // Closes it, otherwise the rest would be read as the reply to the next command
    close();
    return QByteArray();
}

/*!
  Returns the length of the whole reply that begins with \a reply, or -1 if the
  first line has not been received yet.
*/
int64_t TMemcachedDriver::replyLength(const QByteArray &reply)
{
    int64_t len = reply.indexOf(Tf::CRLF);
    if (len < 0) {
        return -1;
    }

    len += 2;
    if (reply.startsWith("VALUE ")) {
        // VALUE <key> <flags> <bytes>\r\n<data block>\r\nEND\r\n
        int64_t bytes = reply.left(len - 2).split(' ').value(3).toLongLong();
        len += bytes + 2 + 5;
    }
    return len;
}
