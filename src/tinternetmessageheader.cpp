/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "thttputility.h"
#include "tsystemglobal.h"
#include <TInternetMessageHeader>
using namespace Tf;

/*!
  \class TInternetMessageHeader
  \brief The TInternetMessageHeader class contains the header fields of an
  internet message, such as an HTTP message or an e-mail. The names of the
  fields are case-insensitive.
*/

/*!
  \fn TInternetMessageHeader::TInternetMessageHeader()
  Constructs an empty Internet message header.
*/

/*!
  Copy constructor.
*/
TInternetMessageHeader::TInternetMessageHeader(const TInternetMessageHeader &other) :
    _headerPairList(other._headerPairList)
{
}

/*!
  Constructs an Internet message header by parsing \a str.
*/
TInternetMessageHeader::TInternetMessageHeader(const QByteArray &str)
{
    parse(str);
}

/*!
  Returns true if the Internet message header has an entry with the given
  \a key; otherwise returns false.
*/
bool TInternetMessageHeader::hasRawHeader(const QByteArray &key) const
{
    return !rawHeader(key).isNull();
}

/*!
  Returns the value of the header field \a key. If there are multiple fields with
  the \a key, the first one is returned. If there is no such field, a null byte
  array is returned.
*/
QByteArray TInternetMessageHeader::rawHeader(const QByteArray &key) const
{
    for (const auto &p : _headerPairList) {
        if (qstricmp(p.first.constData(), key.constData()) == 0) {
            return p.second;
        }
    }
    return QByteArray();
}

/*!
  Returns the values of all the header fields \a key, in the order of the fields.
*/
QByteArrayList TInternetMessageHeader::rawHeaders(const QByteArray &key) const
{
    QByteArrayList list;
    for (const auto &p : _headerPairList) {
        if (qstricmp(p.first.constData(), key.constData()) == 0) {
            list << p.second;
        }
    }
    return list;
}

/*!
  Returns the list of the names of all header fields.
*/
QByteArrayList TInternetMessageHeader::rawHeaderList() const
{
    QByteArrayList list;
    list.reserve(_headerPairList.size());
    for (const auto &p : _headerPairList) {
        list << p.first;
    }
    return list;
}

/*!
  Sets the header field \a key to the \a value. If there is already a field with
  the \a key, it is overwritten; if \a value is null, it is removed.
*/
void TInternetMessageHeader::setRawHeader(const QByteArray &key, const QByteArray &value)
{
    if (!hasRawHeader(key)) {
        _headerPairList << RawHeaderPair(key, value);
        return;
    }

    QByteArray val = value;
    for (QMutableListIterator<RawHeaderPair> it(_headerPairList); it.hasNext();) {
        RawHeaderPair &p = it.next();
        if (qstricmp(p.first.constData(), key.constData()) == 0) {
            if (val.isNull()) {
                it.remove();
            } else {
                p.second = val;
                val.clear();
            }
        }
    }
}

/*!
  Adds a header field \a key of the \a value. Even if there is already a field
  with the \a key, another one is added. Nothing is done if \a key is empty or
  \a value is null.
*/
void TInternetMessageHeader::addRawHeader(const QByteArray &key, const QByteArray &value)
{
    if (key.isEmpty() || value.isNull())
        return;

    _headerPairList << RawHeaderPair(key, value);
}

/*!
  Returns the value of the header field content-type.
*/
QByteArray TInternetMessageHeader::contentType() const
{
    return rawHeader(QByteArrayLiteral("Content-Type"));
}

/*!
  Sets the value of the header field content-type to \a type.
*/
void TInternetMessageHeader::setContentType(const QByteArray &type)
{
    setRawHeader(QByteArrayLiteral("Content-Type"), type);
}

/*!
  Returns the value of the header field content-length, or 0 if there is no such
  field.
*/
int64_t TInternetMessageHeader::contentLength() const
{
    if (_contentLength < 0) {
        _contentLength = rawHeader(QByteArrayLiteral("Content-Length")).toLongLong();
    }
    return _contentLength;
}

/*!
  Sets the value of the header field content-length to \a len.
*/
void TInternetMessageHeader::setContentLength(int64_t len)
{
    setRawHeader(QByteArrayLiteral("Content-Length"), QByteArray::number((qlonglong)len));
    _contentLength = len;
}

/*!
  Returns the value of the header field Date.
*/
QByteArray TInternetMessageHeader::date() const
{
    return rawHeader(QByteArrayLiteral("Date"));
}

/*!
  Sets the value of the header field Date to \a date.
*/
void TInternetMessageHeader::setDate(const QByteArray &date)
{
    setRawHeader(QByteArrayLiteral("Date"), date);
}

/*!
  Sets the header field Date to the current time in GMT.
*/
void TInternetMessageHeader::setCurrentDate()
{
    setDate(THttpUtility::getUTCTimeString());
}

/*!
  Sets the header field Date to the \a dateTime with the offset of the time zone,
  in the format for e-mails.
*/
void TInternetMessageHeader::setDate(const QDateTime &dateTime)
{
    setRawHeader(QByteArrayLiteral("Date"), THttpUtility::toHttpDateTimeString(dateTime));
}

/*!
  Sets the value of the header field Date to \a utc as Coordinated
  Universal Time.
*/
// void TInternetMessageHeader::setDateUTC(const QDateTime &utc)
// {
//     setRawHeader("Date", THttpUtility::toHttpDateTimeUTCString(utc));
// }

/*!
  Returns a byte array representation of the Internet message header.
*/
QByteArray TInternetMessageHeader::toByteArray() const
{
    QByteArray res;
    res.reserve(_headerPairList.size() * 64);
    for (const auto &p : _headerPairList) {
        res += p.first;
        res += ": ";
        res += p.second;
        res += CRLF;
    }

    res += CRLF;
    return res;
}

/*!
  Parses the \a header. This function is for internal use only.
*/
void TInternetMessageHeader::parse(const QByteArray &header)
{
    QByteArray field, value;
    int i = 0;
    int headerlen;

    value.reserve(255);

    headerlen = header.indexOf(CRLFCRLF);
    if (headerlen < 0)
        headerlen = header.length();

    while (i < headerlen) {
        int j = header.indexOf(':', i);  // field-name
        if (j < 0)
            break;

        field = header.mid(i, j - i).trimmed();

        // any number of LWS is allowed before and after the value
        ++j;
        value.resize(0);
        do {
            i = header.indexOf('\n', j);
            if (i < 0) {
                i = header.length();
            }

            if (!value.isEmpty())
                value += ' ';

            value += header.mid(j, i - j).trimmed();
            j = ++i;
        } while (i < headerlen && (header.at(i) == ' ' || header.at(i) == '\t'));

        _headerPairList << qMakePair(field, value);
    }
}

/*!
  Removes all header fields with the \a key.
*/
void TInternetMessageHeader::removeAllRawHeaders(const QByteArray &key)
{
    for (QMutableListIterator<RawHeaderPair> it(_headerPairList); it.hasNext();) {
        RawHeaderPair &p = it.next();
        if (qstricmp(p.first.constData(), key.constData()) == 0) {
            it.remove();
        }
    }
}

/*!
  Removes the first header field with the \a key.
*/
void TInternetMessageHeader::removeRawHeader(const QByteArray &key)
{
    for (QMutableListIterator<RawHeaderPair> it(_headerPairList); it.hasNext();) {
        RawHeaderPair &p = it.next();
        if (qstricmp(p.first.constData(), key.constData()) == 0) {
            it.remove();
            break;
        }
    }
}

/*!
  Returns true if the Internet message header is empty; otherwise
  returns false.
 */
bool TInternetMessageHeader::isEmpty() const
{
    return _headerPairList.isEmpty();
}

/*!
  Removes all the entries from the Internet message header.
*/
void TInternetMessageHeader::clear()
{
    _headerPairList.clear();
    _contentLength = -1;
}

/*!
  Assigns \a other to this internet message header and returns a reference
  to this header.
*/
TInternetMessageHeader &TInternetMessageHeader::operator=(const TInternetMessageHeader &other)
{
    _headerPairList = other._headerPairList;
    return *this;
}
