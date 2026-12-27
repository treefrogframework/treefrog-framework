/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QBuffer>
#include <QFile>
#include <THttpResponse>
#include <THttpUtility>
#include <TSystemGlobal>

/*!
  \class THttpResponse
  \brief The THttpResponse class contains the information of an HTTP response.
  \sa TActionController::httpResponse(), THttpClient
*/

/*!
  \fn THttpResponse::THttpResponse()
  Constructor.
*/

/*!
  Constructor with the header \a header and the body \a body.
*/
THttpResponse::THttpResponse(const THttpResponseHeader &header, const QByteArray &body) :
    resHeader(header), tmpByteArray(body)
{
    if (!tmpByteArray.isNull()) {
        bodyDevice = new QBuffer(&tmpByteArray);
    }
}

/*!
  Destructor.
*/
THttpResponse::~THttpResponse()
{
    delete bodyDevice;
}

/*!
  Returns true if the body is null; otherwise returns false.
*/
bool THttpResponse::isBodyNull() const
{
    return !bodyDevice;
}

/*!
  Sets the body to \a body. If \a body is null, the response has no body.
*/
void THttpResponse::setBody(const QByteArray &body)
{
    delete bodyDevice;
    tmpByteArray = body;
    bodyDevice = (tmpByteArray.isNull()) ? nullptr : new QBuffer(&tmpByteArray);
}

/*!
  Returns the body. If the body is a file set by setBodyFile(), an empty array
  is returned; use bodyIODevice() for it.
*/
QByteArray THttpResponse::body() const
{
    if (bodyDevice) {
        QBuffer *buf = dynamic_cast<QBuffer *>(bodyDevice);
        if (buf) {
            return buf->buffer();
        }
    }
    return QByteArray();
}

/*!
  Sets the content of the file \a filePath as the body. If the file can't be
  opened, the response has no body.
*/
void THttpResponse::setBodyFile(const QString &filePath)
{
    delete bodyDevice;
    bodyDevice = nullptr;

    QFile *fp = new QFile(filePath);
    if (fp->exists()) {
        if (fp->open(QIODevice::ReadOnly)) {
            // Success!
            bodyDevice = fp;
            return;
        } else {
            tSystemError("faild to open file: {}", filePath);
        }
    } else {
        tSystemError("file not found: {}", filePath);
    }

    // Error
    delete fp;
}


/*!
  Clears the header and the body.
*/
void THttpResponse::clear()
{
    resHeader.clear();
    tmpByteArray.clear();
    delete bodyDevice;
    bodyDevice = nullptr;
}


/*!
  \fn THttpResponseHeader &THttpResponse::header()
  Returns the header of the response.
*/

/*!
  \fn const THttpResponseHeader &THttpResponse::header() const
  Returns the header of the response.
*/

/*!
  \fn QIODevice *THttpResponse::bodyIODevice()
  Returns the device to read the body, or null if there is no body.
*/

/*!
  \fn int64_t THttpResponse::bodyLength() const
  Returns the number of bytes of the body.
*/
