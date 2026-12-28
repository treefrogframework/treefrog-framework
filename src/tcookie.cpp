/* Copyright (c) 2020, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TCookie>

static const QByteArrayList SameSiteValidations = {"strict", "lax", "none"};


/*!
  Constructs a cookie with the \a name and the \a value.
*/
TCookie::TCookie(const QByteArray &name, const QByteArray &value) :
    QNetworkCookie(name, value)
{
}


/*!
  Copy constructor.
*/
TCookie::TCookie(const TCookie &other) :
    QNetworkCookie(other),
    _maxAge(other._maxAge),
    _sameSite(other._sameSite)
{
}


/*!
  Constructs a cookie from the QNetworkCookie object \a other.
*/
TCookie::TCookie(const QNetworkCookie &other) :
    QNetworkCookie(other)
{
}


/*!
  Assignment operator.
*/
TCookie &TCookie::operator=(const TCookie &other)
{
    QNetworkCookie::operator=(other);
    _maxAge = other._maxAge;
    _sameSite = other._sameSite;
    return *this;
}


/*!
  Sets the attribute SameSite to \a sameSite, which must be "Strict", "Lax" or
  "None", case-insensitively. If it is empty, the attribute isn't output.
  Returns false without setting if \a sameSite is another value.
*/
bool TCookie::setSameSite(const QByteArray &sameSite)
{
    if (sameSite.isEmpty() || SameSiteValidations.contains(sameSite.toLower())) {
        _sameSite = sameSite;
        return true;
    }
    return false;
}


/*!
  Swaps this cookie with \a other.
*/
void TCookie::swap(TCookie &other)
{
    QNetworkCookie::swap(other);
    std::swap(_maxAge, other._maxAge);
    std::swap(_sameSite, other._sameSite);
}


/*!
  Returns the raw form of this cookie, which is output in the Set-Cookie header.
*/
QByteArray TCookie::toRawForm(QNetworkCookie::RawForm form) const
{
    QByteArray raw = QNetworkCookie::toRawForm(form);

    if (_maxAge > 0) {
        raw += "; Max-Age=";
        raw += QByteArray::number((qlonglong)_maxAge);
    }

    if (!_sameSite.isEmpty()) {
        raw += "; SameSite=";
        raw += _sameSite;
    }
    return raw;
}


/*!
  Returns true if this cookie is not equal to \a other.
*/
bool TCookie::operator!=(const TCookie &other) const
{
    return !operator==(other);
}


/*!
  Returns true if this cookie is equal to \a other, including the attributes.
*/
bool TCookie::operator==(const TCookie &other) const
{
    return QNetworkCookie::operator==(other) && _maxAge == other._maxAge && _sameSite == other._sameSite;
}


/*!
  Parses the \a cookieString of a Set-Cookie header and returns the list of the
  cookies.
*/
QList<TCookie> TCookie::parseCookies(const QByteArray &cookieString)
{
    QList<TCookie> ret;
    auto cookieList = QNetworkCookie::parseCookies(cookieString);
    for (auto &cookie : cookieList) {
        ret << TCookie(cookie);
    }
    return ret;
}

/*!
  \fn int64_t TCookie::maxAge() const
  Returns the attribute Max-Age in seconds. It is a negative value if it hasn't
  been set.
*/

/*!
  \fn void TCookie::setMaxAge(int64_t maxAge)
  Sets the attribute Max-Age to \a maxAge seconds. The attribute is output only if
  it is greater than 0. To delete a cookie of the client, set a past date by
  setExpirationDate().
*/

/*!
  \fn QByteArray TCookie::sameSite() const
  Returns the attribute SameSite, or an empty array if it hasn't been set.
*/
