/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <TActionContext>
#include <THttpRequest>
#include <THttpUtility>
#include <TMultipartFormData>
#include <TTemporaryFile>
#include <TWebApplication>
# include <QStringDecoder>
using namespace Tf;

const QFile::Permissions TMultipartFormData::DefaultPermissions = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
const QFile::Permissions TMimeEntity::DefaultPermissions = TMultipartFormData::DefaultPermissions;

/*!
  \class TMimeHeader
  \brief The TMimeHeader class contains the header of a MIME entity.
  \sa TMimeEntity
*/

/*!
  Copy constructor.
*/
TMimeHeader::TMimeHeader(const TMimeHeader &other) :
    _headers(other._headers)
{
}

/*!
  Assignment operator.
 */
TMimeHeader &TMimeHeader::operator=(const TMimeHeader &other)
{
    _headers = other._headers;
    return *this;
}

/*!
  Returns the value of the header field \a headerName, which is
  case-insensitive.
*/
QByteArray TMimeHeader::header(const QByteArray &headerName) const
{
    QByteArray name = headerName.toLower();
    for (const auto &p : _headers) {
        if (p.first.toLower() == name) {
            return p.second;
        }
    }
    return QByteArray();
}

/*!
  Adds the header field \a headerName of the \a value.
*/
void TMimeHeader::setHeader(const QByteArray &headerName, const QByteArray &value)
{
    _headers << qMakePair(headerName, value);
}

/*!
  Returns the value of the parameter \a name in the header field
  content-disposition.
*/
QByteArray TMimeHeader::contentDispositionParameter(const QByteArray &name) const
{
    QByteArray disp = header("content-disposition");
    QMap<QByteArray, QByteArray> params = parseHeaderParameter(disp);
    return params[name];
}

/*!
  Returns the value of the 'name' parameter in the header field
  content-disposition.
*/
QByteArray TMimeHeader::dataName() const
{
    return contentDispositionParameter("name");
}

/*!
  Returns the parameter 'filename' of the header field content-disposition, i.e.
  the name of the file on the client. As it is given by the client, don't use it
  as a path on the server without validation.
*/
QString TMimeHeader::originalFileName() const
{
    return QString::fromUtf8(contentDispositionParameter("filename").data());
}


int TMimeHeader::skipWhitespace(const QByteArray &text, int from)
{
    from = qMax(from, 0);
    while (from < text.length()) {
        char c = text[from];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            break;
        }
        ++from;
    }
    return from;
}

/*!
  Parses the value \a header of a header field and returns the map of its
  parameters. Internal use only.
*/
QMap<QByteArray, QByteArray> TMimeHeader::parseHeaderParameter(const QByteArray &header)
{
    QMap<QByteArray, QByteArray> result;
    int pos = 0;

    for (;;) {
        pos = skipWhitespace(header, pos);
        if (pos >= header.length()) {
            return result;
        }
        int semicol = header.indexOf(';', pos);
        if (semicol < 0) {
            semicol = header.length();
        }

        QByteArray key;
        int equal = header.indexOf('=', pos);
        if (equal < 0 || equal > semicol) {
            key = header.mid(pos, semicol - pos).trimmed();
            if (!key.isEmpty()) {
                result.insert(key, QByteArray());
            }
            pos = semicol + 1;
            continue;
        }

        key = header.mid(pos, equal - pos).trimmed();
        pos = equal + 1;

        pos = skipWhitespace(header, pos);
        if (pos >= header.length()) {
            return result;
        }

        QByteArray value;
        if (header[pos] == '"') {
            ++pos;
            while (pos < header.length()) {
                char c = header.at(pos);
                if (c == '"') {
                    // end of quoted text
                    break;
                    // } else if (c == '\\') {
                    //     ++pos;
                    //     if (pos >= header.length()) {
                    //         // broken header
                    //         return result;
                    //     }
                    //     c = header[pos];
                }

                value += c;
                ++pos;
            }
        } else {
            while (pos < header.length()) {
                char c = header.at(pos);
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ';') {
                    break;
                }
                value += c;
                ++pos;
            }
        }

        result.insert(key, value);
    }
    return result;
}

/*!
  \class TMimeEntity
  \brief The TMimeEntity class represents an uploaded file in the
  multipart/form-data.
  \sa TMultipartFormData::entity(), TMultipartFormData::entityList()
*/

/*!
  Copy constructor.
*/
TMimeEntity::TMimeEntity(const TMimeEntity &other) :
    _entity(other._entity)
{
}

/*!
  Assignment operator.
 */
TMimeEntity &TMimeEntity::operator=(const TMimeEntity &other)
{
    _entity = other._entity;
    return *this;
}

/*!
  Constructor with the header \a header and the body \a body.
*/
TMimeEntity::TMimeEntity(const TMimeHeader &header, const QString &body)
{
    _entity.first = header;
    _entity.second = body;
}

/*!
  Returns the header field content-type, i.e. the media type declared by the
  client.
*/
QString TMimeEntity::contentType() const
{
    return header("content-type");
}

/*!
  Returns the size of the uploaded file in bytes. If the file doesn't exist, e.g.
  after renameUploadedFile(), -1 is returned.
*/
int64_t TMimeEntity::fileSize() const
{
    QFileInfo fi(_entity.second);
    if (!fi.exists()) {
        return -1;
    }
    return fi.size();
}

/*!
  Moves the uploaded file, which is a temporary file, to \a newName and sets the
  \a permissions. If \a newName is a relative path, it is regarded as a path from
  the application root directory. If the file \a newName exists, it is overwritten
  if \a overwrite is true; otherwise false is returned.

  Uploaded files that aren't moved are removed when the request is completed.
  Returns true if successful; otherwise returns false.
*/
bool TMimeEntity::renameUploadedFile(const QString &newName, bool overwrite, QFile::Permissions permissions)
{
    QString path = uploadedFilePath();
    if (path.isEmpty()) {
        return false;
    }

    QFile file(path);
    if (!file.exists()) {
        return false;
    }

    QString newpath = QDir::isAbsolutePath(newName) ? newName : Tf::app()->webRootPath() + newName;
    QFile newfile(newpath);
    if (newfile.exists()) {
        if (overwrite) {
            newfile.remove();
        } else {
            return false;
        }
    }

    file.setPermissions(permissions);
#ifdef Q_OS_WIN
    bool ret = file.copy(newpath);
    file.remove();  // maybe fail here, but will be removed after.
    return ret;
#else
    return file.rename(newpath);
#endif
}

/*!
  Returns the absolute path of the temporary file. If this isn't an uploaded
  file, an empty string is returned.
*/
QString TMimeEntity::uploadedFilePath() const
{
    // check original filename
    return (header().isEmpty() || header().contentDispositionParameter("filename").isEmpty()) ? QString() : _entity.second;
}


/*!
  \class TMultipartFormData
  \brief The TMultipartFormData class represents data of the media type
  multipart/form-data, i.e. uploaded files and form items.

  The files are stored in temporary files, which are removed when the request is
  completed; move the necessary files by renameUploadedFile(). The maximum size of
  a request is specified by the option LimitRequestBody in application.ini.

  \code
  // <input type="file" name="picture">
  void PictureController::upload()
  {
      auto &formdata = request().multipartFormData();
      if (formdata.size("picture") > 0) {
          QString path = "public/pictures/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
          formdata.renameUploadedFile("picture", path);
      }

      // <input type="file" name="photos[]" multiple>
      for (auto &entity : formdata.entityList("photos")) {
          tDebug() << entity.originalFileName() << entity.fileSize();
      }
      redirect(urla("index"));
  }
  \endcode
  \sa THttpRequest::multipartFormData(), TViewHelper::formTag()
*/

/*!
  Constructs a empty multipart/form-data object with the boundary
  \a boundary.
*/
TMultipartFormData::TMultipartFormData(const QByteArray &boundary) :
    _dataBoundary(boundary)
{
}

/*!
  Constructs a multipart/form-data object by parsing \a formData with
  the boundary \a boundary.
*/
TMultipartFormData::TMultipartFormData(const QByteArray &formData, const QByteArray &boundary, TActionContext *context) :
    _dataBoundary(boundary)
{
    QByteArray data(formData);
    QBuffer buffer(&data);
    parse(&buffer, context);
}

/*!
  Constructs a multipart/form-data object by parsing the content of
  the file with the given \a bodyFilePath.
*/
TMultipartFormData::TMultipartFormData(const QString &bodyFilePath, const QByteArray &boundary, TActionContext *context) :
    _dataBoundary(boundary), _bodyFile(bodyFilePath)
{
    QFile file(bodyFilePath);
    parse(&file, context);
}

/*!
  Returns true if the multipart/form-data object has no data;
  otherwise returns false.
*/
bool TMultipartFormData::isEmpty() const
{
    return _postParameters.isEmpty() && _uploadedFiles.isEmpty();
}

/*!
  Returns true if there is a form item whose name is \a name, \a name[...] or
  \a name[...][...]; otherwise returns false.
*/
bool TMultipartFormData::hasFormItem(const QString &name) const
{
    return THttpRequest::hasItem(name, _postParameters);
}

/*!
  Returns the value of the form item \a name. If there is no such item, an empty
  string is returned.
*/
QString TMultipartFormData::formItemValue(const QString &name) const
{
    return THttpRequest::itemValue(name, QString(), _postParameters);
}

/*!
  Clears the data.
*/
void TMultipartFormData::clear()
{
    _dataBoundary.resize(0);
    _postParameters.clear();
    _uploadedFiles.clear();
}

/*!
  Returns the values of all form items whose name is equal to \a name.
*/
QStringList TMultipartFormData::allFormItemValues(const QString &name) const
{
    return THttpRequest::allItemValues(name, _postParameters);
}

/*
  Returns a list of QVariant values whose name is equal to \a name
  from the multipart/form-data.
  */
QVariantList TMultipartFormData::formItemVariantList(const QString &key) const
{
    return THttpRequest::itemVariantList(key, _postParameters);
}

/*!
  Returns the map of the form items whose name is \a key[...]. The keys of the map
  are the strings in the brackets.
  \sa THttpRequest::formItems()
*/
QVariantMap TMultipartFormData::formItems(const QString &key) const
{
    return THttpRequest::itemMap(key, _postParameters);
}

/*!
  Returns all form items as a map of names and values.
*/
QVariantMap TMultipartFormData::formItems() const
{
    return THttpRequest::itemMap(_postParameters);
}

/*!
  Returns the media type of the uploaded file of the item \a dataName, which is
  declared by the client.
*/
QString TMultipartFormData::contentType(const QByteArray &dataName) const
{
    return entity(dataName).contentType();
}

/*!
  Returns the original name of the uploaded file of the item \a dataName.
  \sa TMimeHeader::originalFileName()
*/
QString TMultipartFormData::originalFileName(const QByteArray &dataName) const
{
    return entity(dataName).originalFileName();
}

/*!
  Returns the size in bytes of the uploaded file of the item \a dataName. If there
  is no such file, -1 is returned.
  \warning This function must be called before renameUploadedFile().
*/
int64_t TMultipartFormData::size(const QByteArray &dataName) const
{
    return entity(dataName).fileSize();
}

/*!
  Moves the uploaded file of the item \a dataName to \a newName. Returns true if
  successful; otherwise returns false.
  \warning This function must not be called more than once for a file.
  \sa TMimeEntity::renameUploadedFile()
*/
bool TMultipartFormData::renameUploadedFile(const QByteArray &dataName, const QString &newName, bool overwrite, QFile::Permissions permissions)
{
    return entity(dataName).renameUploadedFile(newName, overwrite, permissions);
}

/*!
  Returns the absolute path of the temporary file of the item \a dataName.
*/
QString TMultipartFormData::uploadedFilePath(const QByteArray &dataName) const
{
    return entity(dataName).uploadedFilePath();
}

/*!
  Reads from the I/O device \a dev and parses it.
*/
void TMultipartFormData::parse(QIODevice *dev, TActionContext *context)
{
    if (!dev->isOpen()) {
        if (!dev->open(QIODevice::ReadOnly)) {
            return;
        }
    }

    QStringDecoder decoder(Tf::app()->encodingForHttpOutput());

    while (!dev->atEnd()) {  // up to EOF
        TMimeHeader header = parseMimeHeader(dev);
        if (!header.isEmpty()) {
            QByteArray type = header.header("content-type");
            if (!type.isEmpty()) {
                if (!header.originalFileName().isEmpty()) {
                    QString contFile = writeContent(dev, context);
                    if (!contFile.isEmpty()) {
                        _uploadedFiles << TMimeEntity(header, contFile);
                    }
                }
            } else {
                QByteArray name = header.dataName();
                QByteArray cont = parseContent(dev);
                _postParameters << QPair<QString, QString>(decoder.decode(name), decoder.decode(cont));
            }
        }
    }
}

/*!
  Reads MIME headers from the I/O device \a dev and parses it.
*/
TMimeHeader TMultipartFormData::parseMimeHeader(QIODevice *dev) const
{
    if (!dev->isOpen()) {
        return TMimeHeader();
    }

    TMimeHeader header;
    while (!dev->atEnd()) {
        QByteArray line = dev->readLine();
        if (line == CRLF || (!_dataBoundary.isEmpty() && line.startsWith(_dataBoundary))) {
            break;
        }

        int i = line.indexOf(':');
        if (i > 0) {
            header.setHeader(line.left(i).trimmed(), line.mid(i + 1).trimmed());
        }
    }
    return header;
}

/*!
  Reads MIME contents from the I/O device \a dev and parses it.
*/
QByteArray TMultipartFormData::parseContent(QIODevice *dev) const
{
    if (!dev->isOpen()) {
        return QByteArray();
    }

    QByteArray content;
    while (!dev->atEnd()) {
        QByteArray line = dev->readLine();
        if (line.startsWith(_dataBoundary)) {
            break;
        }
        content += line;
    }
    return content.trimmed();
}

/*!
  Parses the multipart data and writes the one content to a file.
  Returns the file name.
 */
QString TMultipartFormData::writeContent(QIODevice *dev, TActionContext *context) const
{
    if (!dev->isOpen() || !context) {
        return QString();
    }

    TTemporaryFile &out = context->createTemporaryFile();
    if (!out.open()) {
        return QString();
    }

    while (!dev->atEnd()) {
        QByteArray line = dev->readLine();
        if (line.startsWith(_dataBoundary)) {
            int64_t size = qMax(out.size() - 2, Q_INT64_C(0));
            out.resize(size);  // Truncates the CR+LF
            break;
        }

        if (out.write(line) < 0) {
            return QString();
        }
    }
    out.close();
    return out.absoluteFilePath();
}

/*!
  Returns true if there is an uploaded file of the item \a dataName; otherwise
  returns false.
*/
bool TMultipartFormData::hasEntity(const QByteArray &dataName) const
{
    for (auto &p : _uploadedFiles) {
        if (p.header().dataName() == dataName) {
            return true;
        }
    }
    return false;
}

/*!
  Returns the uploaded file of the item \a dataName. If there is no such file, an
  empty entity is returned.
*/
TMimeEntity TMultipartFormData::entity(const QByteArray &dataName) const
{
    for (auto &p : _uploadedFiles) {
        if (p.header().dataName() == dataName) {
            return p;
        }
    }
    return TMimeEntity();
}

/*!
  Returns the list of the uploaded files of the item \a dataName[]. The brackets
  can be omitted.
*/
QList<TMimeEntity> TMultipartFormData::entityList(const QByteArray &dataName) const
{
    QList<TMimeEntity> list;

    QByteArray k = dataName;
    if (!k.endsWith("[]")) {
        k += QByteArrayLiteral("[]");
    }

    for (auto &p : _uploadedFiles) {
        if (p.header().dataName() == k) {
            list << p;
        }
    }
    return list;
}


/*!
  \fn const TMimeHeader &TMimeEntity::header() const
  Returns a reference to the MIME header contained in this entity.
*/

/*!
  \fn TMimeHeader &TMimeEntity::header()
  Returns a reference to the MIME header contained in this entity.
*/

/*!
  \fn QByteArray TMimeEntity::header(const QByteArray &headerName) const
  Returns the value of the header \a headerName contained in this entity.
*/

/*!
 \fn QByteArray TMimeEntity::dataName() const
 Returns the parameter 'name' of the header field content-disposition
 in this entity.
*/

/*!
  \fn QString TMimeEntity::originalFileName() const
  Returns the original name of the file contained in this entity.
*/

/*!
  \fn bool TMimeHeader::isEmpty() const
  Returns true if the MIME header is empty; otherwise returns false.
*/
