/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TActionView>
#include <THtmlAttribute>

/*!
  \class THtmlAttribute
  \brief The THtmlAttribute class represents attributes of an HTML element.

  It is a list of the pairs of a name and a value. In a template, it is usually
  created by the function TViewHelper::a().

  \code
  <%== inputTextTag("name", "", a("class", "wide") | a("maxlength", "20")) %>
  \endcode
  \sa TViewHelper::a()
*/

/*!
  Constructs an attribute \a key="\a value".
*/
THtmlAttribute::THtmlAttribute(const QString &key, const QString &value)
{
    QList<QPair<QString, QString>>::append(qMakePair(key, value));
}

/*!
  Copy constructor.
*/
THtmlAttribute::THtmlAttribute(const THtmlAttribute &other) :
    QList<QPair<QString, QString>>(*static_cast<const QList<QPair<QString, QString>> *>(&other))
{
}

/*!
  Constructs attributes from the \a list of the pairs of a name and a value.
*/
THtmlAttribute::THtmlAttribute(const QList<QPair<QString, QString>> &list) :
    QList<QPair<QString, QString>>(list)
{
}

/*!
  Returns true if the HTML attributes contains an item with key \a key;
  otherwise returns false.
*/
bool THtmlAttribute::contains(const QString &key) const
{
    for (const auto &p : *this) {
        if (p.first == key)
            return true;
    }
    return false;
}

/*!
  Inserts an attribute \a key="\a value" at the beginning. If \a value is null,
  only the name is output.
*/
void THtmlAttribute::prepend(const QString &key, const QString &value)
{
    QList<QPair<QString, QString>>::prepend(qMakePair(key, value));
}

/*!
  Inserts an attribute \a key="\a value" at the end. If \a value is null, only the
  name is output.
*/
void THtmlAttribute::append(const QString &key, const QString &value)
{
    QList<QPair<QString, QString>>::append(qMakePair(key, value));
}

/*!
  Inserts an attribute \a key="\a value" at the end and returns a reference to
  this object.
*/
THtmlAttribute &THtmlAttribute::operator()(const QString &key, const QString &value)
{
    append(key, value);
    return *this;
}

/*!
  Assignment operator.
*/
THtmlAttribute &THtmlAttribute::operator=(const THtmlAttribute &other)
{
    QList<QPair<QString, QString>>::operator=(*static_cast<const QList<QPair<QString, QString>> *>(&other));
    return *this;
}

/*!
  Returns the attributes that contain all the items of this object followed by
  the ones of \a other.
*/
THtmlAttribute THtmlAttribute::operator|(const THtmlAttribute &other) const
{
    THtmlAttribute attr(*this);
    return attr + other;
}

/*!
  Returns the string of the attributes, which begins with a space. If \a escape is
  true, the values are HTML-escaped.
*/
QString THtmlAttribute::toString(bool escape) const
{
    QString string;
    for (const auto &p : *this) {
        string.append(" ").append(p.first);
        if (!p.second.isNull()) {
            string.append("=\"");
            string.append(escape ? THttpUtility::htmlEscape(p.second) : p.second);
            string.append("\"");
        }
    }
    return string;
}


/*!
  \fn THtmlAttribute::THtmlAttribute()
  Constructor.
*/
