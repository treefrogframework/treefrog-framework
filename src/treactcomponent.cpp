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
    jsLoader(new TJSLoader(moduleName, TJSLoader::Jsx)), loadedTime()
{
    QStringList paths = searchPaths;
    paths << TJSLoader::defaultSearchPaths();
    jsLoader->setSearchPaths(searchPaths);
    jsLoader->import("React", "react-with-addons");
    jsLoader->import("ReactDOMServer", "react-dom-server");
}


/*!
  Adds the module \a moduleName to be loaded before the component.
  \sa TJSLoader::import()
*/
void TReactComponent::import(const QString &moduleName)
{
    jsLoader->import(moduleName);
}


/*!
  Adds the module \a moduleName to be assigned to the variable \a defaultMember
  before the component is loaded.
*/
void TReactComponent::import(const QString &defaultMember, const QString &moduleName)
{
    jsLoader->import(defaultMember, moduleName);
}


/*!
  Renders the \a component written in JSX, e.g.\ "<Hello/>", and returns the HTML.
  If the module can't be loaded, returns an empty string. The module is reloaded
  if its file has been updated.
*/
QString TReactComponent::renderToString(const QString &component)
{
    auto *context = jsLoader->load();

    if (loadedTime.isNull()) {
        loadedTime = QDateTime::currentDateTime();
    } else {
        if (context) {
            QFileInfo fi(context->modulePath());
            if (context->modulePath().isEmpty() || (fi.exists() && fi.lastModified() > loadedTime)) {
                context = jsLoader->load(true);
                loadedTime = QDateTime::currentDateTime();
            }
        }
    }

    if (!context) {
        return QString();
    }

    QString func = QLatin1String("ReactDOMServer.renderToString(") + TJSLoader::compileJsx(component) + QLatin1String(");");
    tSystemDebug("TReactComponent func: {}", func);
    return context->evaluate(func).toString();
}

/*!
  \fn QDateTime TReactComponent::loadedDateTime() const
  Returns the date and time at which the module was loaded.
*/
