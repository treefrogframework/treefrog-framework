/* Copyright (c) 2025, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tactioncontextroutine.h"
#include "THttpRequest"
#include <QMutexLocker>


constexpr int64_t SMALL_FILE_LENGTH = 64 * 1024;


void TActionContextRoutine::start(THttpRequest &request, const std::function<void(const Result &)> &flushed)
{
    _flushedHandler = flushed;
    _flushed = false;
    result = Result();  // Clears the previous result, this object is reused in a keep-alive connection
    result.keepAlive = (keepAliveTimeout() > 0 && isKeepAliveRequested(request.header()));

    TActionContext::setCurrentActionContext(this);
    execute(request);
    if (result.response.isEmpty()) {
        // Failed to create any response
        createErrorResponse(Tf::StatusCode::InternalServerError);
    }
    if (_flushed && result.autoRemove) {
        _autoRemoveFiles.removeAll(result.fileName);  // May be still sending, not removed in release()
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
    if (_flushed) {
        return 0;  // Has been sent already
    }

    if (_immediateResponse) {
        result.keepAlive = false;
    }

    if (result.keepAlive) {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("Keep-Alive"));
    } else {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("close"));
    }

    if (result.autoRemove) {
        _autoRemoveFiles << result.fileName;  // Overwrites the response, removes the file in release()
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
            if (file->size() <= SMALL_FILE_LENGTH) {
                // Reads it here and sends it with the header, to reduce the work of the event loop
                QFile smallFile(file->fileName());
                if (smallFile.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
                    const QByteArray data = smallFile.read(SMALL_FILE_LENGTH + 1);
                    if (data.size() == file->size()) {
                        result.response += data;
                        return result.response.length();
                    }
                }
            }

            result.fileName = file->fileName();
            bytes += file->size();
            // Must not be removed in release() because it has not been sent yet
            result.autoRemove = (_autoRemoveFiles.removeAll(result.fileName) > 0);
        } else {
            tSystemError("Invalid body [{}:{}]", __FILE__, __LINE__);
        }
    }
    return bytes;
}

/*!
  Sends the response while the action is still running.
*/
void TActionContextRoutine::flushSocket()
{
    if (!_flushed && _flushedHandler && !result.response.isEmpty()) {
        _flushed = true;
        _flushedHandler(result);
    }
}


void TActionContextRoutine::closeSocket()
{
    result.keepAlive = false;

    if (_flushed) {
        // The access log has been written, prevents it from being written again at the end of the action
        TAccessLogger written {std::move(_accessLogger)};
    }
}
