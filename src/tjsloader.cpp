/* Copyright (c) 2016-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tjsloader.h"
#include "tsystemglobal.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <TWebApplication>

// #define tSystemError(fmt, ...)  printf(fmt "\n", ## __VA_ARGS__)
// #define tSystemDebug(fmt, ...)  printf(fmt "\n", ## __VA_ARGS__)

/*!
  \class TJSLoader
  \brief The TJSLoader class loads a JavaScript module on the server side.

  \code
  // Loads script/hello.js, which has "module.exports = function(name) {...}"
  TJSModule *js = TJSLoader("hello", "hello").load();
  if (js) {
      QString str = js->call("hello", QJSValue("World")).toString();
  }
  \endcode

  The modules are searched for in the paths of the setting \a JavaScriptPath in
  the application.ini; the default is "script;node_modules". JavaScript is
  executed by QJSEngine, so the functions of Node.js and of browsers aren't
  available.

  Each module loaded by require() has its own \a module and \a exports. All the
  modules required in a file are loaded before the file is executed, even those
  required in a function. If modules require each other, one of them gets the
  \a exports of the other before it is filled; use it after loading, and don't
  replace \a module.exports in such modules.
  \sa TJSModule, TJSInstance
*/

namespace {
QMap<QString, TJSModule *> jsContexts;
QStringList defaultPaths;
QRecursiveMutex gMutex;
}


const QMap<int, QString> suffixMap = {
    {TJSLoader::Default, "js"},
    {TJSLoader::Jsx, "jsx"},
};


static QString read(const QString &filePath)
{
    QFile script(filePath);

    if (filePath.isEmpty()) {
        tSystemError("TJSLoader invalid file path");
        return QString();
    }

    if (!script.exists()) {
        tSystemError("TJSLoader file not found: {}", filePath);
        return QString();
    }

    if (!script.open(QIODevice::ReadOnly)) {
        // open error
        tSystemError("TJSLoader file open error: {}", filePath);
        return QString();
    }

    QTextStream stream(&script);
    QString program = stream.readAll();
    script.close();
    tSystemDebug("TJSLoader file read: {}", script.fileName());
    return program;
}


static bool isCommentPosition(const QString &content, int pos)
{
    if (pos < 0 || pos >= content.length()) {
        return false;
    }

    int idx = 0;
    while (idx < pos) {
        QChar ch = content[idx++];
        if (ch == '/') {
            auto str = content.mid(idx - 1, 2);
            if (str == "/*") {
                if ((idx = content.indexOf("*/", idx)) < 0) {
                    break;
                }
                idx += 2;
            } else if (str == "//") {
                if ((idx = content.indexOf(QChar::LineFeed, idx)) < 0) {
                    break;
                }
                idx++;
            }
        } else if (ch == '\"') {
            if ((idx = content.indexOf("\"", idx)) < 0) {
                break;
            }
            idx++;

        } else if (ch == '\'') {
            if ((idx = content.indexOf("'", idx)) < 0) {
                break;
            }
            idx++;
        }
    }
    return (idx != pos);
}

/*!
  Constructs a loader of the module \a moduleName, whose suffix (.js or .jsx) can
  be omitted. The code of the module is evaluated as is, so its global functions
  can be called. Specify Jsx as \a alt for a file in JSX.
*/
TJSLoader::TJSLoader(const QString &moduleName, AltJS alt) :
    _module(moduleName), _altJs(alt), _member(), _searchPaths(defaultPaths)
{
}

/*!
  Constructs a loader that assigns what the module \a moduleName exports to the
  variable \a defaultMember, i.e.\
  var \a defaultMember = require( \a moduleName );
*/
TJSLoader::TJSLoader(const QString &defaultMember, const QString &moduleName, AltJS alt) :
    _module(moduleName), _altJs(alt), _member(defaultMember), _searchPaths(defaultPaths)
{
}

/*!
  Loads the JavaScript module and returns the JavaScript context
  if successful; otherwise returns null pointer.

  The context is cached in the process and shared by all the threads, so the file
  is read only at the first time. If \a reload is true, the module is loaded
  again. The returned object is owned by the framework and must not be deleted.
*/
TJSModule *TJSLoader::load(bool reload)
{
    if (_module.isEmpty()) {
        return nullptr;
    }

    QMutexLocker lock(&gMutex);
    QString key = _member + QLatin1Char(';') + _module;
    TJSModule *context = jsContexts.value(key);

    if (reload && context) {
        jsContexts.remove(key);
        context->deleteLater();
        context = nullptr;
    }

    if (!context) {
        context = new TJSModule();
        QJSValue res;

        for (auto &p : (const QList<QPair<QString, QString>> &)_importFiles) {
            // Imports as JavaScript
            res = TJSLoader(p.first, p.second, Default).importTo(context, false);
             if (res.isError() || res.isNull()) {
                context->deleteLater();
                return nullptr;
             }
        }

        res = importTo(context, true);
        if (res.isError() || res.isNull()) {
            context->deleteLater();
            context = nullptr;
        } else {
            jsContexts.insert(key, context);
        }
    }
    return context;
}


/*!
  Searches the paths for the module \a moduleName and returns the file path.
*/
QString TJSLoader::search(const QString &moduleName, AltJS alt) const
{
    QString filePath;

    for (const auto &spath : _searchPaths) {
        QString p = spath.trimmed();
        if (p.isEmpty()) {
            continue;
        }

        QDir path(p);
        if (!path.isAbsolute()) {
            path = QDir(Tf::app()->webRootPath() + p);
        }

        const QString suffix = QChar('.') + suffixMap.value(alt);
        QString mod = (moduleName.endsWith(suffix)) ? moduleName : (moduleName + suffix);
        QString fpath = path.absoluteFilePath(mod);
        if (QFileInfo(fpath).exists()) {
            filePath = fpath;
            break;
        }

        // search package.json
        path = QDir(path.filePath(moduleName));
        QFile packageJson(path.filePath("package.json"));
        if (packageJson.exists() && packageJson.open(QIODevice::ReadOnly)) {
            auto json = QJsonDocument::fromJson(packageJson.readAll()).object();
            auto mainjs = json.value("main").toString();
            if (!mainjs.isEmpty()) {
                filePath = path.absoluteFilePath(mainjs);
                break;
            }
        }
    }
    return QFileInfo(filePath).canonicalFilePath();
}


/*!
  Returns the absolute path of the module \a moduleName referred to in the
  directory \a dir.
*/
QString TJSLoader::absolutePath(const QString &moduleName, const QDir &dir, AltJS alt) const
{
    QString filePath;

    if (moduleName.isEmpty()) {
        return filePath;
    }

    QFileInfo fi(moduleName);
    const QString suffix = QChar('.') + suffixMap.value(alt);

    if (fi.isAbsolute()) {
        filePath = (fi.suffix().toLower() == suffixMap.value(_altJs)) ? moduleName : (moduleName + suffix);
    } else if (moduleName.startsWith("./")) {
        QString mod = (fi.suffix().toLower() == suffixMap.value(_altJs)) ? moduleName : (moduleName + suffix);
        filePath = dir.absoluteFilePath(mod);
    } else if (dir.exists(moduleName + suffix)) {
        filePath = dir.absoluteFilePath(moduleName + suffix);
    } else {
        filePath = search(moduleName, alt);
    }

    if (filePath.isEmpty()) {
        tSystemError("TJSLoader file not found: {}", moduleName);
    } else {
        filePath = QFileInfo(filePath).canonicalFilePath();
    }
    return filePath;
}


/*!
  Adds the module \a moduleName to be evaluated before the main module. This must
  be called before load().
*/
void TJSLoader::import(const QString &moduleName)
{
    import(QString(), moduleName);
}


/*!
  Adds the module \a moduleName to be assigned to the variable \a defaultMember
  before the main module is loaded. This must be called before load().
*/
void TJSLoader::import(const QString &defaultMember, const QString &moduleName)
{
    for (auto &p : (const QList<QPair<QString, QString>> &)_importFiles) {
        if (p.first == defaultMember && p.second == moduleName) {
            return;
        }
    }
    _importFiles << qMakePair(defaultMember, moduleName);
}


/*!
  Loads the module into the \a context. Internal use only.
*/
QJSValue TJSLoader::importTo(TJSModule *context, bool isMain) const
{
    QJSValue ret(QJSValue::NullValue);
    QString program;
    QString filePath;

    if (!context) {
        tSystemError("TJSLoader value error  [{}:{}]", __FILE__, __LINE__);
        return ret;
    }

    if (_member.isEmpty()) {
        // loads module
        filePath = search(_module, _altJs);
        if (filePath.isEmpty()) {
            tSystemError("TJSLoader: Module not found: {}", _module);
            return ret;
        }

        program = read(filePath);
        if (_altJs == Jsx) {
            // Compiles JSX
            program = compileJsx(program);
        }
        replaceRequire(context, program, QFileInfo(filePath).dir());

    } else {
        // requires module
        program = QString("var %1 = require('%2');").arg(_member).arg(_module);
        replaceRequire(context, program, QDir("."));
        filePath = absolutePath(_module, QDir("."), _altJs);
    }

    if (program.isEmpty()) {
        return ret;
    }

    ret = context->evaluate(program, _module);
    if (ret.isError()) {
        tSystemError("TJSLoader evaluation: Uncaught exception at line {} : {}", ret.property("lineNumber").toInt(), ret.toString());
    } else {
        tSystemDebug("TJSLoader evaluation completed: {}", _module);

        if (isMain) {
            context->_modulePath = filePath;
            tSystemDebug("TJSLoader Module path: {}", context->_modulePath);
        }
    }
    return ret;
}


/*!
  Loads the module, which exports a constructor, and returns a new instance
  created by it with the argument \a arg.
*/
TJSInstance TJSLoader::loadAsConstructor(const QJSValue &arg) const
{
    QJSValueList args = {arg};
    return loadAsConstructor(args);
}


/*!
  Loads the module, which exports a constructor, and returns a new instance
  created by it with the arguments \a args. If it fails, returns an undefined
  value.
*/
TJSInstance TJSLoader::loadAsConstructor(const QJSValueList &args) const
{
    QMutexLocker lock(&gMutex);
    QString constructorName = (_member.isEmpty()) ? QLatin1String("_TF_") + QFileInfo(_module).baseName().replace(QChar('-'), QChar('_')) : _member;
    auto *ctx = TJSLoader(constructorName, _module).load();
    return (ctx) ? ctx->callAsConstructor(constructorName, args) : TJSInstance();
}


/*!
  Adds the \a paths before the search paths of this loader. A relative path is
  relative to the web root directory.
*/
void TJSLoader::setSearchPaths(const QStringList &paths)
{
    _searchPaths = paths + _searchPaths;
}


/*!
  Sets the default search paths to \a paths. The application server sets the
  value of the setting \a JavaScriptPath when it starts.
*/
void TJSLoader::setDefaultSearchPaths(const QStringList &paths)
{
    QMutexLocker lock(&gMutex);
    defaultPaths = paths;
}


/*!
  Returns the default search paths.
*/
QStringList TJSLoader::defaultSearchPaths()
{
    QMutexLocker lock(&gMutex);
    return defaultPaths;
}


/*!
  Expands the require() functions in the \a content. Internal use only.
*/
void TJSLoader::replaceRequire(TJSModule *context, QString &content, const QDir &dir) const
{
    const QRegularExpression rx("require\\s*\\(\\s*[\"']([^\\(\\)\"' ,]+)[\"']\\s*\\)");

    if (!context || content.isEmpty()) {
        return;
    }

    int pos = 0;
    auto crc = content.toLatin1();
    const QString varprefix = QLatin1String("_tf%1_") + QString::number(qChecksum(crc), 36) + "_%2";

    for (;;) {
        auto match = rx.match(content, pos);
        if (!match.hasMatch()) {
            break;
        }

        pos = match.capturedStart();
        if (isCommentPosition(content, pos)) {
            pos += match.capturedLength();
            continue;
        }

        QString varName;
        auto module = match.captured(1);
        auto filePath = absolutePath(module, dir, Default);

        if (!module.isEmpty() && !filePath.isEmpty()) {
            // Check if it's loaded file
            varName = context->_loadedFiles.value(filePath);

            if (varName.isEmpty()) {
                varName = varprefix.arg(QString::number(Tf::rand32_r(), 36)).arg(QString::number(pos, 36));
                // Defines a function that returns the exports of the module, which has its own 'module' object
                context->evaluate(QString("var %1=function(){return %1.module.exports;};%1.module={exports:{}};").arg(varName));
                // Inserts the file path before loading the module, because modules may require each other
                context->_loadedFiles.insert(filePath, varName);

                auto require = read(filePath);
                // replaces 'require'
                replaceRequire(context, require, QFileInfo(filePath).dir());
                require.prepend("(function(module,exports){");
                require.append(QString("\n})(%1.module,%1.module.exports);").arg(varName));  // The last line may be a comment

                QJSValue res = context->evaluate(require, module);
                if (res.isError()) {
                    tSystemError("TJSLoader evaluation error: {}", module);
                    context->evaluate(varName + ".module.exports=undefined;");
                    context->_loadedFiles.remove(filePath);
                } else {
                    tSystemDebug("TJSLoader evaluation completed: {}", module);
                }
            }

            const QString call = varName + "()";
            content.replace(pos, match.capturedLength(), call);
            pos += call.length();
        } else {
            pos++;
        }
    }
}


/*!
  Compiles the code \a jsx in JSX to JavaScript and returns it. The module
  JSXTransformer is required in the search paths; if it can't be loaded, returns
  an empty string.
*/
QString TJSLoader::compileJsx(const QString &jsx)
{
    auto *transform = TJSLoader("JSXTransformer", "JSXTransformer").load();
    if (!transform) {
        tSystemError("TJSLoader: JSXTransformer can't be loaded");
        return QString();
    }

    QJSValue jscode = transform->call("JSXTransformer.transform", QJSValue(jsx));
    //tSystemDebug("code:{}", qUtf8Printable(jscode.property("code").toString()));
    return jscode.property("code").toString();
}
