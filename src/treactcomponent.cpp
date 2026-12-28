/* Copyright (c) 2016-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <TJSLoader>
#include <TReactComponent>

/*!
  \class TReactComponent
  \brief The TReactComponent class renders a component of React on the server side.

  \code
  TReactComponent component("Hello");  // script/Hello.jsx
  QString html = component.renderToString("<Hello name=\"World\"/>");
  \endcode

  The modules react-with-addons and react-dom-server are required in the search
  paths of JavaScript.
  \sa TJSLoader
*/

//#define tSystemError(fmt, ...)  printf(fmt "\n", ## __VA_ARGS__)
//#define tSystemDebug(fmt, ...)  printf(fmt "\n", ## __VA_ARGS__)


/*!
  Constructs a component of the JSX module \a moduleName. The \a searchPaths are
  searched before the default search paths.
*/
TReactComponent::TReactComponent(const QString &moduleName, const QStringList &searchPaths) :
    _jsLoader(new TJSLoader(moduleName, TJSLoader::Jsx)), _loadedTime()
{
    QStringList paths = searchPaths;
    paths << TJSLoader::defaultSearchPaths();
    _jsLoader->setSearchPaths(searchPaths);
    _jsLoader->import("React", "react-with-addons");
    _jsLoader->import("ReactDOMServer", "react-dom-server");
}


/*!
  Destructor. The loaded modules remain cached.
*/
TReactComponent::~TReactComponent()
{
    delete _jsLoader;
}


/*!
  Adds the module \a moduleName to be loaded before the component.
  \sa TJSLoader::import()
*/
void TReactComponent::import(const QString &moduleName)
{
    _jsLoader->import(moduleName);
}


/*!
  Adds the module \a moduleName to be assigned to the variable \a defaultMember
  before the component is loaded.
*/
void TReactComponent::import(const QString &defaultMember, const QString &moduleName)
{
    _jsLoader->import(defaultMember, moduleName);
}


/*!
  Renders the \a component written in JSX, e.g.\ "<Hello/>", and returns the HTML.
  If the module or JSXTransformer can't be loaded, returns an empty string. The
  module is reloaded if its file has been updated.
*/
QString TReactComponent::renderToString(const QString &component)
{
    auto *context = _jsLoader->load();

    if (_loadedTime.isNull()) {
        _loadedTime = QDateTime::currentDateTime();
    } else {
        if (context) {
            QFileInfo fi(context->modulePath());
            if (context->modulePath().isEmpty() || (fi.exists() && fi.lastModified() > _loadedTime)) {
                context = _jsLoader->load(true);
                _loadedTime = QDateTime::currentDateTime();
            }
        }
    }

    if (!context) {
        return QString();
    }

    const QString code = TJSLoader::compileJsx(component);
    if (code.isEmpty()) {
        return QString();
    }

    QString func = QLatin1String("ReactDOMServer.renderToString(") + code + QLatin1String(");");
    tSystemDebug("TReactComponent func: {}", func);
    return context->evaluate(func).toString();
}

/*!
  \fn QDateTime TReactComponent::loadedDateTime() const
  Returns the date and time at which the module was loaded.
*/
