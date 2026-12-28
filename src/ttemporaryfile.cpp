/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QDir>
#include <TAppSettings>
#include <TTemporaryFile>
#include <TWebApplication>

/*!
  \class TTemporaryFile
  \brief The TTemporaryFile class is a temporary file created in the directory
  of the setting \a UploadTemporaryDirectory in the application.ini.

  The file is deleted when the object is destroyed. To use a file until the end
  of an action, create it by TActionContext::createTemporaryFile(). This class
  inherits QTemporaryFile.

  \code
  // In an action of a controller
  TTemporaryFile &file = context()->createTemporaryFile();
  if (file.open()) {
      file.write(data);
      file.close();
      sendFile(file.absoluteFilePath(), "text/csv", "report.csv");
  }
  \endcode
  \sa https://doc.qt.io/qt-6/qtemporaryfile.html
*/

/*!
  Constructor. The file isn't created until open() is called. If the directory of
  the setting doesn't exist, the temporary directory of the system is used.
*/
TTemporaryFile::TTemporaryFile()
{
    QString tmppath;

    if (Tf::app()) {
        tmppath = Tf::appSettings()->value(Tf::UploadTemporaryDirectory).toString().trimmed();
        if (!tmppath.isEmpty() && QDir::isRelativePath(tmppath)) {
            tmppath = Tf::app()->webRootPath() + tmppath + "/";
        }

        if (!QDir(tmppath).exists()) {
            tmppath = "";
        }
    }

    if (tmppath.trimmed().isEmpty()) {
        tmppath = QDir::tempPath();
    }

    if (!tmppath.endsWith("/")) {
        tmppath += "/";
    }
    setFileTemplate(tmppath + QLatin1String("tf_temp.XXXXXXXXXXXXXXXX"));
}

/*!
  Returns an absolute path including the file name.
*/
QString TTemporaryFile::absoluteFilePath() const
{
    QFileInfo info(*this);
    return info.absoluteFilePath();
}

/*!
  Creates a file with a unique name and opens it in QIODevice::ReadWrite mode.
  Returns true if successful; otherwise returns false.
*/
bool TTemporaryFile::open()
{
    return QTemporaryFile::open();
}


/*!
  This is an overloaded function.
*/
bool TTemporaryFile::open(OpenMode flags)
{
    return QTemporaryFile::open(flags);
}
