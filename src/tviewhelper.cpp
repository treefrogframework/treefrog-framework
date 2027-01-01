/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QFileInfo>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSettings>
#include <TActionController>
#include <TActionView>
#include <TAppSettings>
#include <THttpUtility>
#include <TViewHelper>
#include <TWebApplication>
#include <TSystemGlobal>


/*!
  \class TViewHelper
  \brief The TViewHelper class provides functions for views to create HTML
  tags.

  TActionView inherits this class, so that the functions can be called in the
  templates. They return a string of HTML tags; output it without escape by the
  tag <tt>&lt;%== ... %&gt;</tt> or echo().

  The functions formTag(), selectTag() and tag() return only the start-tag and
  remember the end-tag, which is output by endTag().

  \code
  <%== formTag(urla("create")) %>
    <p>Title: <%== inputTextTag("blog[title]", blog["title"]) %></p>
    <p>Body: <%== textAreaTag("blog[body]", 5, 40, THttpUtility::htmlEscape(blog["body"].toString())) %></p>
    <%== submitTag("Create") %>
  <%== endTag() %>
  \endcode

  The values of the HTML attributes are escaped, but the texts and the contents
  of the elements are not. To specify HTML attributes, use the function a():

  \code
  <%== inputTextTag("name", "", a("class", "wide") | a("maxlength", "20")) %>
  \endcode
  \sa TActionView, THtmlAttribute
*/

/*!
  Creates a \<a\> link tag of the \a text to the \a url with the HTML attributes
  \a attributes. If \a method is Tf::Post, the link submits a POST request with
  the authenticity token by JavaScript; otherwise a GET request is sent.
*/
QString TViewHelper::linkTo(const QString &text, const QUrl &url, Tf::HttpMethod method, const THtmlAttribute &attributes) const
{
    return linkTo(text, url, method, QString(), attributes);
}

/*!
  Creates a \<a\> link tag of the \a text to the \a url. The link is processed
  only if the JavaScript expression \a jsCondition is evaluated as true.

  \code
  <%== linkTo("Delete", urla("remove", blog.id()), Tf::Post, "confirm('Are you sure?')") %>
  \endcode
*/
QString TViewHelper::linkTo(const QString &text, const QUrl &url, Tf::HttpMethod method, const QString &jsCondition, const THtmlAttribute &attributes) const
{
    QString string("<a href=\"");
    string.append(url.toString(QUrl::FullyEncoded)).append("\"");

    if (method == Tf::HttpMethod::Post) {
        string.append(" onclick=\"");
        if (!jsCondition.isEmpty()) {
            string.append("if (").append(jsCondition).append(") { ");
        }

        string += "var f = document.createElement('form'); document.body.appendChild(f); f.method = 'post'; f.action = this.href;";

        // Authenticity token
        QString token = actionView()->authenticityToken();
        if (!token.isEmpty()) {
            string += " var i = document.createElement('input'); f.appendChild(i); i.type = 'hidden'; i.name = 'authenticity_token'; i.value = '";
            string += token;
            string += "';";
        }
        string += " f.submit();";

        if (!jsCondition.isEmpty()) {
            string += " }";
        }
        string += " return false;\"";
    } else {
        if (!jsCondition.isEmpty()) {
            string.append(" onclick=\"return ").append(jsCondition).append(";\"");
        }
    }

    string.append(attributes.toString()).append(">").append(text).append("</a>");
    return string;
}

/*!
  Creates a \<a\> link tag of the \a text that opens the \a url in a popup window
  with the name \a windowName. The \a size and the position \a topLeft of the
  window can be specified. The \a windowStyle is a string of the other window
  features passed to the JavaScript function window.open(), such as
  "menubar=no,scrollbars=yes". The link is processed only if the JavaScript
  expression \a jsCondition is empty or evaluated as true.
*/
QString TViewHelper::linkToPopup(const QString &text, const QUrl &url, const QString &windowName,
    const QSize &size, const QPoint &topLeft, const QString &windowStyle,
    const QString &jsCondition, const THtmlAttribute &attributes) const
{
    QString string("<a href=\"");
    string.append(url.toString()).append("\"");

    string += " onclick=\"";
    if (!jsCondition.isEmpty()) {
        string.append("if (").append(jsCondition).append(") { ");
    }

    string += "window.open(this.href";
    if (!windowName.isEmpty()) {
        string.append(", '").append(windowName).append("'");
    }

    string += ", '";
    if (size.isValid()) {
        string.append("width=").append(QString::number(size.width())).append(",height=").append(QString::number(size.height()));
    }

    if (!topLeft.isNull()) {
        if (string.right(1) != "'")
            string += ",";
        string.append("top=").append(QString::number(topLeft.y())).append(",left=").append(QString::number(topLeft.x()));
    }

    if (!windowStyle.isEmpty()) {
        if (string.right(1) != "'")
            string += ",";
        string += windowStyle;
    }
    string += "');";

    if (!jsCondition.isEmpty()) {
        string += " }";
    }
    string += " return false;\"";

    string.append(attributes.toString()).append(">").append(text).append("</a>");
    return string;
}

/*!
  Creates a \<a\> link tag of the \a text whose onclick handler executes the
  JavaScript code \a function.
*/
QString TViewHelper::linkToFunction(const QString &text, const QString &function,
    const THtmlAttribute &attributes) const
{
    QString string("<a href=\"#\" onclick=\"");
    QString func = function.trimmed();
    if (!func.isEmpty() && !func.endsWith(";")) {
        func += QLatin1Char(';');
    }
    string += func;
    string += QLatin1String(" return false;\"");
    string += attributes.toString();
    string += QLatin1Char('>');
    string += text;
    string += QLatin1String("</a>");
    return string;
}

/*!
  Creates an input tag of type="button" with the label \a text, whose onclick
  handler executes the JavaScript code \a function.
*/
QString TViewHelper::buttonToFunction(const QString &text, const QString &function,
    const THtmlAttribute &attributes) const
{
    QString onclick = function.trimmed();
    if (!onclick.isEmpty() && !onclick.endsWith(";")) {
        onclick += QLatin1Char(';');
    }
    onclick += QLatin1String(" return false;");

    THtmlAttribute attr = attributes;
    attr.prepend("onclick", onclick);
    attr.prepend("value", text);
    attr.prepend("type", "button");
    return selfClosingTag("input", attr);
}

/*!
  Creates the start-tag of a form that is submitted to the \a url, and a hidden
  input tag of the authenticity token if the CSRF protection is enabled.
  Output the end-tag by endTag().

  The \a method must be Tf::Post or Tf::Get; the other methods are regarded as
  Tf::Get. To upload files, set \a multipart to true, which creates a form of
  multipart/form-data.

  \code
  <%== formTag(urla("upload"), Tf::Post, true) %>
    <%== inputFileTag("picture") %>
    <%== submitTag("Upload") %>
  <%== endTag() %>
  \endcode
  \sa endTag(), inputAuthenticityTag()
*/
QString TViewHelper::formTag(const QUrl &url, Tf::HttpMethod method, bool multipart,
    const THtmlAttribute &attributes)
{
    QString string;
    string.append("<form action=\"").append(url.toString()).append("\"");

    if (multipart) {
        string += " enctype=\"multipart/form-data\"";
    }

    string += " method=";
    string += (method == Tf::HttpMethod::Post) ? "\"post\"" : "\"get\"";

    string.append(attributes.toString()).append(">").append(inputAuthenticityTag());
    _endTags << endTag("form");
    return string;
}

/*!
  Creates an end-tag of the element \a name.
*/
QString TViewHelper::endTag(const QString &name) const
{
    QString string = "</";
    string += name;
    string += QLatin1Char('>');
    return string;
}

/*!
  Returns the end-tag of the element that was opened last by formTag(),
  selectTag() or tag(), and forgets it. Returns an empty string if there is no
  such element.
*/
QString TViewHelper::endTag()
{
    return (_endTags.isEmpty()) ? QString() : _endTags.takeLast();
}

/*!
  Returns the end-tags of all elements opened by formTag(), selectTag() or
  tag(), from the last opened one to the first, and forgets them.
*/
QString TViewHelper::allEndTags()
{
    QString tags;
    while (!_endTags.isEmpty()) {
        tags += _endTags.takeLast();
    }
    return tags;
}

/*!
  Creates an \<input\> tag with the attributes type=\a type, name=\a name and
  value=\a value. The attribute value is omitted if \a value is null.
*/
QString TViewHelper::inputTag(const QString &type, const QString &name, const QVariant &value,
    const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (!value.isNull()) {
        attr.prepend("value", value.toString());
    }
    attr.prepend("name", name);
    attr.prepend("type", type);
    return selfClosingTag("input", attr);
}

/*!
  Creates an input tag of type="checkbox" with name=\a name and
  value=\a value. If \a checked is true, it is checked.
*/
QString TViewHelper::checkBoxTag(const QString &name, const QVariant &value, bool checked, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (checked)
        attr.append("checked", "checked");
    return inputTag("checkbox", name, value, attr);
}

/*!
  Creates an input tag of type="checkbox" with name=\a name and
  value=\a value. It is checked if \a value is not empty and equal to
  \a checkedValue.
*/
QString TViewHelper::checkBoxTag(const QString &name, const QVariant &value, const QVariant &checkedValue, const THtmlAttribute &attributes) const
{
    return checkBoxTag(name, value, (!value.toString().isEmpty() && value == checkedValue), attributes);
}

/*!
  Creates an input tag of type="checkbox" with name=\a name and
  value=\a value. It is checked if \a value is not empty and contained in
  \a checkedValues.
*/
QString TViewHelper::checkBoxTag(const QString &name, const QString &value, const QStringList &checkedValues, const THtmlAttribute &attributes) const
{
    return checkBoxTag(name, value, (!value.isEmpty() && checkedValues.contains(value)), attributes);
}

/*!
  Creates an input tag of type="checkbox" with name=\a name and
  value=\a value. It is checked if \a value is not empty and contained in
  \a checkedValues.
*/
QString TViewHelper::checkBoxTag(const QString &name, const QVariant &value, const QVariantList &checkedValues, const THtmlAttribute &attributes) const
{
    return checkBoxTag(name, value, (!value.toString().isEmpty() && checkedValues.contains(value)), attributes);
}

/*!
  Creates an input tag of type="radio" with name=\a name and value=\a value.
  If \a checked is true, it is checked.
*/
QString TViewHelper::radioButtonTag(const QString &name, const QVariant &value, bool checked, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (checked)
        attr.append("checked", "checked");
    return inputTag("radio", name, value, attr);
}

/*!
  Creates an input tag of type="radio" with name=\a name and value=\a value.
  It is checked if \a value is not empty and equal to \a checkedValue.
*/
QString TViewHelper::radioButtonTag(const QString &name, const QVariant &value, const QVariant &checkedValue,
    const THtmlAttribute &attributes) const
{
    return radioButtonTag(name, value, (!value.toString().isEmpty() && value == checkedValue), attributes);
}

/*!
  Creates the start-tag of a \<select\> element with name=\a name and
  size=\a size. If \a multiple is true, multiple options can be selected. Output
  the end-tag by endTag().

  \code
  <%== selectTag("color") %>
    <%== optionTags(QStringList {"red", "green", "blue"}, "green") %>
  <%== endTag() %>
  \endcode
  \sa optionTag(), optionTags(), endTag()
*/
QString TViewHelper::selectTag(const QString &name, int size, bool multiple, const THtmlAttribute &attributes)
{
    THtmlAttribute attr = attributes;
    attr.prepend("size", QString::number(size));
    attr.prepend("name", name);

    if (multiple)
        attr.prepend("multiple", QString());

    return tag("select", attr);
}

/*!
  Creates an \<option\> element with the \a text and value=\a value for a select
  element. If \a selected is true, it is selected.
  \sa selectTag()
*/
QString TViewHelper::optionTag(const QString &text, const QVariant &value, bool selected,
    const THtmlAttribute &attributes) const
{
    QString ret;
    THtmlAttribute attr = attributes;

    if (selected)
        attr.prepend("selected", QString());

    attr.prepend("value", value.toString());
    return tag("option", attr, text);
}

/*!
  Creates \<option\> elements for a select element. Each string of \a valueList
  is used as both of the text and the value. The option whose value is equal to
  \a selectedValue is selected.
  \sa selectTag()
*/
QString TViewHelper::optionTags(const QStringList &valueList, const QVariant &selectedValue, const THtmlAttribute &attributes) const
{
    QString ret;
    THtmlAttribute attr = attributes;

    for (auto &val : valueList) {
        if (!val.isEmpty() && val == selectedValue) {
            attr.prepend("selected", QString());
        }
        attr.prepend("value", val);
        ret += tag("option", attr, val);
        attr = attributes;
    }
    return ret;
}

/*!
  Creates \<option\> elements for a select element. Each item of \a valueList
  is used as both of the text and the value. The option whose value is equal to
  \a selectedValue is selected.
  \sa selectTag()
*/
QString TViewHelper::optionTags(const QVariantList &valueList, const QVariant &selectedValue, const THtmlAttribute &attributes) const
{
    QString ret;
    THtmlAttribute attr = attributes;

    for (auto &val : valueList) {
        if (!val.isNull() && val == selectedValue) {
            attr.prepend("selected", QString());
        }
        attr.prepend("value", val.toString());
        ret += tag("option", attr, val.toString());
        attr = attributes;
    }
    return ret;
}

/*!
  Creates \<option\> elements for a select element. Each item of \a valueList is
  a pair of the text and the value. The option whose value is equal to
  \a selectedValue is selected.

  \code
  QList<QPair<QString, QVariant>> list = {{"Japan", 81}, {"France", 33}};
  echo(optionTags(list, 81));
  \endcode
  \sa selectTag()
*/
QString TViewHelper::optionTags(const QList<QPair<QString, QVariant>> &valueList, const QVariant &selectedValue, const THtmlAttribute &attributes) const
{
    QString ret;
    THtmlAttribute attr = attributes;

    for (auto &val : valueList) {
        if (!val.second.isNull() && val.second == selectedValue) {
            attr.prepend("selected", QString());
        }
        attr.prepend("value", val.second.toString());
        ret += tag("option", attr, val.first);
        attr = attributes;
    }
    return ret;
}

/*!
  Creates a hidden input tag of the authenticity token for CSRF protection.
  Returns an empty string if the CSRF protection is disabled both in
  application.ini and by TActionController::csrfProtectionEnabled().
  It isn't necessary to call this function if the form is created by formTag().
*/
QString TViewHelper::inputAuthenticityTag() const
{
    QString tag;
    // Outputs it also in a controller without the protection if the setting is true,
    // because the form can be sent to another controller
    auto *controller = dynamic_cast<const TActionController *>(actionView()->controller());
    if (Tf::appSettings()->value(Tf::EnableCsrfProtectionModule).toBool() || (controller && controller->csrfProtectionEnabled())) {
        QString token = actionView()->authenticityToken();
        if (!token.isEmpty()) {
            tag = inputTag("hidden", "authenticity_token", token, a("id", "authenticity_token"));
        }
    }
    return tag;
}

/*!
  Creates a \<textarea\> element with name=\a name, rows=\a rows and
  cols=\a cols. The \a content is output without HTML escape; escape it by
  THttpUtility::htmlEscape().
*/
QString TViewHelper::textAreaTag(const QString &name, int rows, int cols, const QString &content, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    attr.prepend("cols", QString::number(cols));
    attr.prepend("rows", QString::number(rows));
    attr.prepend("name", name);
    return tag("textarea", attr, content);
}

/*!
  Creates an input tag of type="submit" with the label \a value.
*/
QString TViewHelper::submitTag(const QString &value, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    attr.prepend("value", value);
    attr.prepend("type", "submit");
    return selfClosingTag("input", attr);
}

/*!
  Creates an input tag of type="image" with the image \a src.
  \sa imagePath()
*/
QString TViewHelper::submitImageTag(const QString &src, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    attr.prepend("src", imagePath(src));
    attr.prepend("type", "image");
    return selfClosingTag("input", attr);
}

/*!
  Creates an input tag of type="reset" with the label \a value.
*/
QString TViewHelper::resetTag(const QString &value, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    attr.prepend("value", value);
    attr.prepend("type", "reset");
    return selfClosingTag("input", attr);
}

/*!
  Creates an \<img\> tag of the image \a src, which must be a URL, an absolute
  path from the public directory, or a relative path from the public/images
  directory. If the \a size or the text \a alt is specified, it is set as the
  attributes. The timestamp of the file isn't appended.

  \code
  <%== imageTag("logo.png", QSize(120, 40), "Logo") %>
  \endcode
*/
QString TViewHelper::imageTag(const QString &src, const QSize &size,
    const QString &alt,
    const THtmlAttribute &attributes) const
{
    return imageTag(src, false, size, alt, attributes);
}

/*!
  Creates an \<img\> tag of the image \a src, which must be a URL, an absolute
  path from the public directory, or a relative path from the public/images
  directory. If \a withTimestamp is true, the timestamp of the file is appended
  to the path as a query string, which prevents browsers from using an old
  cache after the file is updated.
*/
QString TViewHelper::imageTag(const QString &src, bool withTimestamp,
    const QSize &size, const QString &alt,
    const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (!alt.isEmpty()) {
        attr.prepend("alt", alt);
    } else {
        attr.prepend("alt", "");  // output 'alt' always
    }

    if (size.height() > 0) {
        attr.prepend("height", QString::number(size.height()));
    }
    if (size.width() > 0) {
        attr.prepend("width", QString::number(size.width()));
    }

    attr.prepend("src", imagePath(src, withTimestamp));
    return selfClosingTag("img", attr);
}


/*!
  Creates an \<img\> tag in which the content of the image \a file is embedded
  as a data URL. The \a mediaType is the media type of the image, such as
  "image/png".
*/
QString TViewHelper::inlineImageTag(const QFileInfo &file, const QString &mediaType,
    const QSize &size, const QString &alt,
    const THtmlAttribute &attributes) const
{
    QByteArray data;
    QFile img(file.absoluteFilePath());
    if (img.open(QIODevice::ReadOnly)) {
        data = img.readAll();
        img.close();
    }
    return inlineImageTag(data, mediaType, size, alt, attributes);
}


/*!
  Creates an \<img\> tag in which the image \a data is embedded as a data URL.
  The \a mediaType is the media type of the image, such as "image/png".
*/
QString TViewHelper::inlineImageTag(const QByteArray &data, const QString &mediaType,
    const QSize &size, const QString &alt,
    const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (!alt.isEmpty()) {
        attr.prepend("alt", alt);
    } else {
        attr.prepend("alt", "");  // output 'alt' always
    }

    if (size.height() > 0) {
        attr.prepend("height", QString::number(size.height()));
    }
    if (size.width() > 0) {
        attr.prepend("width", QString::number(size.width()));
    }

    QByteArray dataUrl = "data:";
    dataUrl += mediaType.toLatin1() + ";base64,";
    dataUrl += data.toBase64();
    attr.prepend("src", dataUrl);
    return selfClosingTag("img", attr);
}

/*!
  Creates a \<link\> tag of the style sheet \a src with the timestamp of the
  file. The \a src must be a URL, an absolute path from the public directory, or
  a relative path from the public/css directory.

  \code
  <%== styleSheetTag("main.css") %>
  \endcode
*/
QString TViewHelper::styleSheetTag(const QString &src, const THtmlAttribute &attributes) const
{
    return styleSheetTag(src, true, attributes);
}

/*!
  Creates a \<link\> tag of the style sheet \a src. The \a src must be a URL, an
  absolute path from the public directory, or a relative path from the
  public/css directory. If \a withTimestamp is true, the timestamp of the file
  is appended to the path as a query string.
*/
QString TViewHelper::styleSheetTag(const QString &src, bool withTimestamp, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;

    if (!attr.contains("rel")) {
        attr.prepend("rel", "stylesheet");
    }
    attr.prepend("href", cssPath(src, withTimestamp));
    return selfClosingTag("link", attr);
}


constexpr auto MANIFEST_PATH = ".vite/manifest.json";


static QJsonObject readManifest(const QString &path)
{
    QJsonObject json;
    QFile manifest(path);

    if (manifest.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QJsonParseError error;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(manifest.readAll(), &error);
        manifest.close();

        if (error.error == QJsonParseError::NoError) {
            json = jsonDoc.object();
        } else {
            tSystemWarn("Manifest parse error [{}]", path);
        }
    } else {
        tSystemWarn("Manifest file not found [{}]", path);
    }
    return json;
}


// Reads the URL of the development server of Vite, and returns it with a slash at the end
static QString viteDevServerUrl()
{
    const QSettings settings(Tf::app()->configPath() + "development.ini", QSettings::IniFormat);
    QString url = settings.value("Vite.DevServerUrl").toString().trimmed();

    if (url.isEmpty()) {
        url = QLatin1String("http://localhost:5173");
    }
    if (!url.endsWith(QLatin1Char('/'))) {
        url += QLatin1Char('/');
    }
    return url;
}


// Returns the manifest of Vite, which is read only once unless it's empty
static QJsonObject viteManifest()
{
    static QMutex mutex;
    static QJsonObject manifestJson;

    QMutexLocker locker(&mutex);
    if (manifestJson.isEmpty()) {
        manifestJson = readManifest(Tf::app()->publicPath() + MANIFEST_PATH);
    }
    return manifestJson;
}


/*!
  Creates \<link\> tags of the style sheets that were built by Vite for the entry
  point \a src, such as "src/main.js". The names of the files are read from the
  manifest file public/.vite/manifest.json. Returns an empty string if there
  is no style sheet.
  \sa viteScriptTag()
*/
QString TViewHelper::viteStyleSheetTag(const QString &src, const THtmlAttribute &attributes) const
{
    QString tag;

    const auto array = viteManifest().value(src).toObject().value("css").toArray();
    for (auto item : array) {
        tag += styleSheetTag("/" + item.toString(), false, attributes);
    }
    return tag;
}

/*!
  Creates a \<script\> element of the JavaScript file \a src with the timestamp
  of the file. The \a src must be a URL, an absolute path from the public
  directory, or a relative path from the public/js directory.

  \code
  <%== scriptTag("main.js", a("type", "module")) %>
  \endcode
*/
QString TViewHelper::scriptTag(const QString &src, const THtmlAttribute &attributes) const
{
    return scriptTag(src, true, attributes);
}

/*!
  Creates a \<script\> element of the JavaScript file \a src. The \a src must be a
  URL, an absolute path from the public directory, or a relative path from the
  public/js directory. If \a withTimestamp is true, the timestamp of the file is
  appended to the path as a query string. The attribute type is
  "text/javascript" unless it is specified in \a attributes.
*/
QString TViewHelper::scriptTag(const QString &src, bool withTimestamp, const THtmlAttribute &attributes) const
{
    THtmlAttribute attr = attributes;
    if (!attr.contains("type")) {
        attr.prepend("type", "text/javascript");
    }
    attr.prepend("src", jsPath(src, withTimestamp));
    return tag("script", attr, QString());
}


/*!
  Creates a \<script\> element of the JavaScript file that was built by Vite for
  the entry point \a name, such as "src/main.js". The name of the file is read
  from the manifest file public/.vite/manifest.json. If the entry point isn't
  found in it, \a name is used as the path.

  \code
  <%== viteScriptTag("src/main.js", a("type", "module")) %>
  \endcode
  \sa viteStyleSheetTag()
*/
QString TViewHelper::viteScriptTag(const QString &name, const THtmlAttribute &attributes) const
{
    QString src = viteManifest().value(name).toObject().value("file").toString();

    if (src.isEmpty()) {
        tSystemWarn("'{}' not found in manifest [{}]", name, MANIFEST_PATH);
        src = name;
    } else {
        src = "/" + src;
    }
    return scriptTag(src, false, attributes);
}

/*!
  Creates the tags that load the entry point \a entry of Vite, such as
  "src/main.js". Write them in the \<head\> element.

  If the database environment is "dev", the tag loads the entry point from the
  development server of Vite, whose URL is Vite.DevServerUrl in development.ini.
  If it isn't set, the URL is http://localhost:5173. Otherwise the tags load the style sheets and the JavaScript file that were
  built by Vite.

  \code
  <%== viteTags("src/main.js") %>
  \endcode
  \sa vueComponent(), viteStyleSheetTag(), viteScriptTag(), databaseEnvironment()
*/
QString TViewHelper::viteTags(const QString &entry) const
{
    if (databaseEnvironment() == QLatin1String("dev")) {
        static const QString devServerUrl = viteDevServerUrl();
        return tag("script", a("type", "module") | a("src", devServerUrl + entry), QString());
    }
    return viteStyleSheetTag(entry) + viteScriptTag(entry, a("type", "module"));
}

/*!
  Creates the elements for mounting the Vue component \a name with the \a props:
  a \<div\> element whose attribute data-vue-component is \a name, and a
  \<script\> element of JSON whose id is "\a name-props". The entry point of the
  front end must find them and mount the component; this function doesn't load it.

  The JSON is escaped so that it can't end the \<script\> element, but users can
  read all of the \a props in the source of the page. The ids are the same if a
  component is output twice in a page, so give it a different name for other
  \a props.

  \code
  <% tfetch(QJsonObject, props); %>
  <%== vueComponent("BlogIndex", props) %>
  \endcode
  \sa viteTags()
*/
QString TViewHelper::vueComponent(const QString &name, const QJsonObject &props) const
{
    const QString json = QString::fromUtf8(QJsonDocument(props).toJson(QJsonDocument::Compact));
    QString html = tag("div", a("data-vue-component", name), QString());
    html += QLatin1Char('\n');
    html += tag("script", a("id", name + QLatin1String("-props")) | a("type", "application/json"), THttpUtility::jsonEscape(json));
    return html;
}

/*!
  Returns an HTML attribute \a key="\a value". Multiple attributes can be joined
  by the operator |.

  \code
  a("class", "menu") | a("id", "top")
  \endcode
*/
THtmlAttribute TViewHelper::a(const QString &key, const QString &value) const
{
    THtmlAttribute attr;
    attr.append(key, value);
    return attr;
}

/*!
  Creates a start-tag of the element \a name with the HTML attributes
  \a attributes. Output the end-tag by endTag().
*/
QString TViewHelper::tag(const QString &name, const THtmlAttribute &attributes)
{
    QString string = QLatin1String("<");
    string += name;
    string += attributes.toString();
    string += QLatin1Char('>');
    _endTags << endTag(name);
    return string;
}

/*!
  Creates a self closing tag of the element \a name if \a selfClose is true;
  otherwise creates a start-tag, whose end-tag must be output by endTag().
*/
QString TViewHelper::tag(const QString &name, const THtmlAttribute &attributes, bool selfClose)
{
    return (selfClose) ? selfClosingTag(name, attributes) : tag(name, attributes);
}

/*!
  Creates an element \a name, which consists of the start-tag with the HTML
  attributes \a attributes, the \a content and the end-tag. The \a content is
  output without HTML escape.
*/
QString TViewHelper::tag(const QString &name, const THtmlAttribute &attributes, const QString &content) const
{
    QString string = QLatin1String("<");
    string += name;
    string += attributes.toString();
    string += QLatin1Char('>');
    string += content;
    string += endTag(name);
    return string;
}

/*!
  Creates a self closing tag of \a name with the given HTML attributes
  \a attributes.
*/
QString TViewHelper::selfClosingTag(const QString &name, const THtmlAttribute &attributes) const
{
    QString string = QLatin1String("<");
    string += name;
    string += attributes.toString();
    string += QLatin1String(" />");
    return string;
}

/*!
  Returns the path of the image \a src. The \a src must be a URL, an absolute
  path from the public directory, or a relative path from the public/images
  directory. If \a withTimestamp is true, the timestamp of the file is appended
  to the path as a query string.
*/
QString TViewHelper::imagePath(const QString &src, bool withTimestamp) const
{
    return srcPath(src, "/images/", withTimestamp);
}

/*!
  Returns the path of the style sheet \a src. The \a src must be a URL, an
  absolute path from the public directory, or a relative path from the
  public/css directory. If \a withTimestamp is true, the timestamp of the file is
  appended to the path as a query string.
*/
QString TViewHelper::cssPath(const QString &src, bool withTimestamp) const
{
    return srcPath(src, "/css/", withTimestamp);
}

/*!
  Returns the path of the JavaScript file \a src. The \a src must be a URL, an
  absolute path from the public directory, or a relative path from the public/js
  directory. If \a withTimestamp is true, the timestamp of the file is appended to
  the path as a query string.
*/
QString TViewHelper::jsPath(const QString &src, bool withTimestamp) const
{
    return srcPath(src, "/js/", withTimestamp);
}

/*!
  Returns the path of the file \a src. A URL is returned as it is. If \a src is
  a relative path, it is regarded as a path from the directory \a dir, such as
  "/images/", in the public directory. If \a withTimestamp is true and the file
  exists, the timestamp of the file is appended to the path as a query string.
*/
QString TViewHelper::srcPath(const QString &src, const QString &dir, bool withTimestamp) const
{
    if (src.contains(QRegularExpression("^[a-z]+://"))) {
        return src;
    }

    QString ret = (src.startsWith('/')) ? src : dir + src;

    if (withTimestamp) {
        QFileInfo fi(Tf::app()->publicPath() + ret);
        if (fi.exists()) {
            ret += QLatin1Char('?');
            ret += QString::number(fi.lastModified().toSecsSinceEpoch());
        }
    }
    return ret;
}


/*!
  Returns the database environment, such as "product" or "dev", which is
  specified by the option -e of the command treefrog.
*/
QString TViewHelper::databaseEnvironment() const
{
    return Tf::app()->databaseEnvironment();
}


/*!
  Forgets all end-tags. Internal use only.
*/
void TViewHelper::clear()
{
    _endTags.clear();
}


/*!
  \fn THtmlAttribute TViewHelper::a() const
  Returns empty HTML attributes.
*/

/*!
  \fn const TActionView *TViewHelper::actionView() const
  Must be overridden by subclasses to return the current action view.
*/
