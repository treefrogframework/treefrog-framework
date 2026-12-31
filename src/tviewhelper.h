#pragma once
#include <QFileInfo>
#include <QJsonObject>
#include <QPair>
#include <QPoint>
#include <QSize>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <TGlobal>
#include <THtmlAttribute>

class TActionView;


class T_CORE_EXPORT TViewHelper {
public:
    virtual ~TViewHelper() { }

    QString linkTo(const QString &text, const QUrl &url,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkTo(const QString &text, const QUrl &url, Tf::HttpMethod method,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkTo(const QString &text, const QUrl &url, Tf::HttpMethod method,
        const QString &jsCondition, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkToPopup(const QString &text, const QUrl &url,
        const QString &windowTitle = QString(),
        const QSize &size = QSize(), const QPoint &topLeft = QPoint(),
        const QString &windowStyle = QString(),
        const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkToIf(bool condition, const QString &text, const QUrl &url,
        Tf::HttpMethod method = Tf::HttpMethod::Get, const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkToUnless(bool condition, const QString &text, const QUrl &url,
        Tf::HttpMethod method = Tf::HttpMethod::Get, const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString linkToFunction(const QString &text, const QString &function,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString buttonToFunction(const QString &text, const QString &function,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchor(const QString &text, const QUrl &url,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchor(const QString &text, const QUrl &url, Tf::HttpMethod method,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchor(const QString &text, const QUrl &url, Tf::HttpMethod method = Tf::HttpMethod::Get,
        const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchorPopup(const QString &text, const QUrl &url,
        const QString &windowTitle = QString(),
        const QSize &size = QSize(), const QPoint &topLeft = QPoint(),
        const QString &windowStyle = QString(),
        const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchorIf(bool condition, const QString &text, const QUrl &url,
        Tf::HttpMethod method = Tf::HttpMethod::Get, const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchorUnless(bool condition, const QString &text, const QUrl &url,
        Tf::HttpMethod method = Tf::HttpMethod::Get, const QString &jsCondition = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString anchorFunction(const QString &text, const QString &function,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString formTag(const QUrl &url, Tf::HttpMethod method = Tf::HttpMethod::Post, bool multipart = false,
        const THtmlAttribute &attributes = THtmlAttribute());

    QString inputTag(const QString &type, const QString &name, const QVariant &value,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inputTextTag(const QString &name, const QVariant &value,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inputFileTag(const QString &name,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inputPasswordTag(const QString &name, const QVariant &value,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inputHiddenTag(const QString &name, const QVariant &value,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString checkBoxTag(const QString &name, const QVariant &value, bool checked = false,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString checkBoxTag(const QString &name, const QString &value, const QStringList &checkedValues,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString checkBoxTag(const QString &name, const QVariant &value, const QVariantList &checkedValues,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString checkBoxTag(const QString &name, const QVariant &value, const QVariant &checkedValue,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString radioButtonTag(const QString &name, const QVariant &value, bool checked = false,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString radioButtonTag(const QString &name, const QVariant &value, const QVariant &checkedValue,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString selectTag(const QString &name, int size = 1, bool multiple = false,
        const THtmlAttribute &attributes = THtmlAttribute());

    QString optionTag(const QString &text, const QVariant &value, bool selected = false,
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString optionTags(const QStringList &valueList, const QVariant &selectedValue = QVariant(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString optionTags(const QVariantList &valueList, const QVariant &selectedValue = QVariant(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString optionTags(const QList<QPair<QString, QVariant>> &valueList, const QVariant &selectedValue = QVariant(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inputAuthenticityTag() const;

    QString textAreaTag(const QString &name, int rows, int cols, const QString &content = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString submitTag(const QString &value, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString submitImageTag(const QString &src, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString resetTag(const QString &value, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString imageTag(const QString &src, const QSize &size = QSize(),
        const QString &alt = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString imageTag(const QString &src, bool withTimestamp,
        const QSize &size = QSize(), const QString &alt = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString imageTag(const QString &src, const THtmlAttribute &attributes) const;

    QString inlineImageTag(const QFileInfo &file, const QString &mediaType,
        const QSize &size = QSize(), const QString &alt = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inlineImageTag(const QFileInfo &file, const QString &mediaType,
        const THtmlAttribute &attributes) const;

    QString inlineImageTag(const QByteArray &data, const QString &mediaType,
        const QSize &size = QSize(), const QString &alt = QString(),
        const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString inlineImageTag(const QByteArray &data, const QString &mediaType,
        const THtmlAttribute &attributes) const;

    QString imageLinkTo(const QUrl &url, const QString &src, bool withTimestamp,
        const QString &alt = QString(), const THtmlAttribute &attributes = THtmlAttribute()) const;
    QString imageLinkTo(const QUrl &url, const QString &src, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString styleSheetTag(const QString &src, const THtmlAttribute &attributes) const;

    QString styleSheetTag(const QString &src, bool withTimestamp = true, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString viteStyleSheetTag(const QString &src, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString scriptTag(const QString &src, const THtmlAttribute &attributes) const;

    QString scriptTag(const QString &src, bool withTimestamp = true, const THtmlAttribute &attributes = THtmlAttribute()) const;

    QString viteScriptTag(const QString &name, const THtmlAttribute &attributes) const;

    QString viteTags(const QString &entry) const;

    QString vueComponent(const QString &name, const QJsonObject &props = QJsonObject()) const;

    QString tag(const QString &name, const THtmlAttribute &attributes);

    QString tag(const QString &name, const THtmlAttribute &attributes, bool selfClose);

    QString tag(const QString &name, const THtmlAttribute &attributes, const QString &content) const;

    QString selfClosingTag(const QString &name, const THtmlAttribute &attributes) const;

    QString endTag(const QString &name) const;

    QString endTag();

    QString allEndTags();

    QString imagePath(const QString &src, bool withTimestamp = true) const;

    QString cssPath(const QString &src, bool withTimestamp = true) const;

    QString jsPath(const QString &src, bool withTimestamp = true) const;

    QString srcPath(const QString &src, const QString &dir, bool withTimestamp = true) const;

    THtmlAttribute a(const QString &key, const QString &value) const;
    THtmlAttribute a() const { return THtmlAttribute(); }

    QString databaseEnvironment() const;

    void clear();

protected:
    virtual const TActionView *actionView() const = 0;

private:
    QStringList _endTags;
};


/*!
  Creates a \<a\> link tag of the \a text to the \a url with the HTML attributes
  \a attributes.

  \code
  <%== linkTo("Show", urla("show", blog.id())) %>
  <%== linkTo("Back", url("Blog", "index"), a("class", "menu")) %>
  \endcode

  The \a text is output without HTML escape, so that it can contain HTML tags.
  Escape it by THttpUtility::htmlEscape() if it is given by users.
  \sa TActionHelper::url(), TActionHelper::urla()
*/
inline QString TViewHelper::linkTo(const QString &text, const QUrl &url, const THtmlAttribute &attributes) const
{
    return linkTo(text, url, Tf::HttpMethod::Get, QString(), attributes);
}

/*!
  Creates a \<a\> link tag of the \a text to the \a url if \a condition is true;
  otherwise returns the \a text only.
  \sa linkTo()
*/
inline QString TViewHelper::linkToIf(bool condition, const QString &text, const QUrl &url, Tf::HttpMethod method,
    const QString &jsCondition, const THtmlAttribute &attributes) const
{
    return condition ? linkTo(text, url, method, jsCondition, attributes) : text;
}

/*!
  Creates a \<a\> link tag of the \a text to the \a url if \a condition is false;
  otherwise returns the \a text only.
  \sa linkTo()
*/
inline QString TViewHelper::linkToUnless(bool condition, const QString &text, const QUrl &url, Tf::HttpMethod method,
    const QString &jsCondition, const THtmlAttribute &attributes) const
{
    return linkToIf(!condition, text, url, method, jsCondition, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkTo().
*/
inline QString TViewHelper::anchor(const QString &text, const QUrl &url, const THtmlAttribute &attributes) const
{
    return linkTo(text, url, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkTo().
*/
inline QString TViewHelper::anchor(const QString &text, const QUrl &url, Tf::HttpMethod method,
    const THtmlAttribute &attributes) const
{
    return linkTo(text, url, method, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkTo().
*/
inline QString TViewHelper::anchor(const QString &text, const QUrl &url, Tf::HttpMethod method,
    const QString &jsCondition, const THtmlAttribute &attributes) const
{
    return linkTo(text, url, method, jsCondition, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkToPopup().
*/
inline QString TViewHelper::anchorPopup(const QString &text, const QUrl &url,
    const QString &windowTitle,
    const QSize &size, const QPoint &topLeft,
    const QString &windowStyle,
    const QString &jsCondition,
    const THtmlAttribute &attributes) const
{
    return linkToPopup(text, url, windowTitle, size, topLeft, windowStyle, jsCondition, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkToIf().
*/
inline QString TViewHelper::anchorIf(bool condition, const QString &text,
    const QUrl &url, Tf::HttpMethod method,
    const QString &jsCondition,
    const THtmlAttribute &attributes) const
{
    return linkToIf(condition, text, url, method, jsCondition, attributes);
}


/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkToUnless().
*/
inline QString TViewHelper::anchorUnless(bool condition, const QString &text,
    const QUrl &url, Tf::HttpMethod method,
    const QString &jsCondition,
    const THtmlAttribute &attributes) const
{
    return linkToUnless(condition, text, url, method, jsCondition, attributes);
}

/*!
  Creates a \<a\> link tag with the given arguments. Equivalent to linkToFunction().
*/
inline QString TViewHelper::anchorFunction(const QString &text,
    const QString &function,
    const THtmlAttribute &attributes) const
{
    return linkToFunction(text, function, attributes);
}

/*!
  Creates an input tag of type="text" with name=\a name and value=\a value. The
  \a value is escaped.
*/
inline QString TViewHelper::inputTextTag(const QString &name, const QVariant &value,
    const THtmlAttribute &attributes) const
{
    return inputTag("text", name, value, attributes);
}

/*!
  Creates an input tag of type="file" with name=\a name. The form must be
  created with the argument multipart of true.
  \sa formTag(), TMultipartFormData
*/
inline QString TViewHelper::inputFileTag(const QString &name,
    const THtmlAttribute &attributes) const
{
    return inputTag("file", name, QVariant(), attributes);
}

/*!
  Creates an input tag of type="password" with name=\a name and value=\a value.
*/
inline QString TViewHelper::inputPasswordTag(const QString &name, const QVariant &value,
    const THtmlAttribute &attributes) const
{
    return inputTag("password", name, value, attributes);
}

/*!
  Creates an input tag of type="hidden" with name=\a name and value=\a value.
*/
inline QString TViewHelper::inputHiddenTag(const QString &name, const QVariant &value,
    const THtmlAttribute &attributes) const
{
    return inputTag("hidden", name, value, attributes);
}

/*!
  This is an overloaded function. Creates an \<img\> tag of the image \a src
  with the HTML attributes \a attributes.
*/
inline QString TViewHelper::imageTag(const QString &src, const THtmlAttribute &attributes) const
{
    return imageTag(src, QSize(), QString(), attributes);
}

/*!
  Creates a \<a\> link tag to the \a url that contains the image \a src. If
  \a withTimestamp is true, the timestamp of the file is appended to the path of
  the image. The \a attributes are set to the \<img\> tag.
  \sa imageTag()
*/
inline QString TViewHelper::imageLinkTo(const QUrl &url, const QString &src, bool withTimestamp,
    const QString &alt, const THtmlAttribute &attributes) const
{
    return linkTo(imageTag(src, withTimestamp, QSize(), alt, attributes), url);
}

/*!
  This is an overloaded function. The timestamp of the file isn't appended.
*/
inline QString TViewHelper::imageLinkTo(const QUrl &url, const QString &src, const THtmlAttribute &attributes) const
{
    return imageLinkTo(url, src, false, QString(), attributes);
}

/*!
  This is an overloaded function. Creates an \<img\> tag in which the content of
  the image \a file is embedded.
*/
inline QString TViewHelper::inlineImageTag(const QFileInfo &file, const QString &mediaType,
    const THtmlAttribute &attributes) const
{
    return inlineImageTag(file, mediaType, QSize(), QString(), attributes);
}

/*!
  This is an overloaded function. Creates an \<img\> tag in which the image
  \a data is embedded.
*/
inline QString TViewHelper::inlineImageTag(const QByteArray &data, const QString &mediaType,
    const THtmlAttribute &attributes) const
{
    return inlineImageTag(data, mediaType, QSize(), QString(), attributes);
}

