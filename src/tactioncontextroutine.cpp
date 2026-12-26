/* Copyright (c) 2025, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tactioncontextroutine.h"
#include "THttpRequest"
#include <QMutexLocker>


static bool isKeepAliveRequested(const THttpRequestHeader &header)
{
    const QByteArray connection = header.rawHeader(QByteArrayLiteral("Connection")).toLower();
    if (header.majorVersion() < 1 || (header.majorVersion() == 1 && header.minorVersion() == 0)) {
        return connection.contains("keep-alive");
    }
    return !connection.contains("close");
}


void TActionContextRoutine::start(THttpRequest &request)
{
    result = Result();  // Clears the previous result, this object is reused in a keep-alive connection
    result.keepAlive = (keepAliveTimeout() > 0 && isKeepAliveRequested(request.header()));

    TActionContext::setCurrentActionContext(this);
    execute(request);
    if (result.response.isEmpty()) {
        // An exception was thrown
        createErrorResponse(Tf::StatusCode::InternalServerError);
    }
    release();
    TActionContext::setCurrentActionContext(nullptr);
}

/*!
  Creates a response of the error \a statusCode, after which the connection
  must be closed.
*/
void TActionContextRoutine::createErrorResponse(Tf::StatusCode statusCode)
{
    result = Result();
    THttpResponseHeader header;
    TActionContext::writeResponse(statusCode, header);
}


int64_t TActionContextRoutine::writeResponse(THttpResponseHeader &header, QIODevice *body)
{
    if (result.keepAlive) {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("Keep-Alive"));
    } else {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("close"));
    }

    if (result.autoRemove) {
        autoRemoveFiles << result.fileName;  // Overwrites the response, removes the file in release()
    }

    // Writes HTTP header
    result.response = header.toByteArray();
    result.fileName.clear();
    result.autoRemove = false;
    int64_t bytes = result.response.length();

    if (body) {
        if (auto *buf = dynamic_cast<QBuffer*>(body); buf) {  // dynamic_cast is faster for QBuffer
            result.response += buf->buffer();
            bytes = result.response.length();
        } else if (auto *file = qobject_cast<QFile*>(body); file) {
            result.fileName = file->fileName();
            bytes += file->size();
            // Must not be removed in release() because it has not been sent yet
            result.autoRemove = (autoRemoveFiles.removeAll(result.fileName) > 0);
        } else {
            tSystemError("Invalid body [{}:{}]", __FILE__, __LINE__);
        }
    }
    return bytes;
}
