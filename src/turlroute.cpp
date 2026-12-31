/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "turlroute.h"
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QTextStream>
#include <THttpUtility>
#include <TSystemGlobal>
#include <TWebApplication>

/*!
  \class TUrlRoute
  \brief The TUrlRoute class represents the routes defined in the
  config/routes.cfg.

  Each line of the file consists of a method, a path and a destination:

  \verbatim
  match  /                      blog.index
  get    "/blog/show/:param"    "blog.show"
  post   /upload/:params        file.upload
  \endverbatim

  The method is one of \a get, \a head, \a post, \a put, \a patch, \a delete,
  \a query, \a options, \a trace, \a connect and \a match, which means any
  method. ":param" is one argument of the action
  and ":params" is zero or more arguments. The destination is "controller.action"
  or a path of a static file that starts with "/".

  If no route matches a request, the URL is interpreted as
  /controller/action/arg1/arg2/...

  If neither the default routing nor a static file is available for the URL and
  only the method differs from the routes, the server responds with 405 (Method
  Not Allowed). It responds to OPTIONS with 204. Both have the Allow header.
  A QUERY request without Content-Type is rejected with 400 before the routing.
  \sa TActionController
*/


const QMap<QString, TRoute::RouteDirective> directiveHash = {
    {"match", TRoute::RouteDirective::Match},
    {"get", TRoute::RouteDirective::Get},
    {"head", TRoute::RouteDirective::Head},
    {"post", TRoute::RouteDirective::Post},
    {"options", TRoute::RouteDirective::Options},
    {"put", TRoute::RouteDirective::Put},
    {"patch", TRoute::RouteDirective::Patch},
    {"delete", TRoute::RouteDirective::Delete},
    {"trace", TRoute::RouteDirective::Trace},
    {"connect", TRoute::RouteDirective::Connect},
    {"query", TRoute::RouteDirective::Query},
};


/*!
  Returns the unique object, which reads the routes.cfg at the first time.
*/
const TUrlRoute &TUrlRoute::instance()
{
    static TUrlRoute urlRoute = []() {
        TUrlRoute route;
        route.parseConfigFile();
        return route;
    }();
    return urlRoute;
}


/*!
  Reads the routes.cfg. Internal use only.
*/
bool TUrlRoute::parseConfigFile()
{
    QFile routesFile(Tf::app()->routesConfigFilePath());

    if (!routesFile.exists()) {
        return false;
    }

    if (!routesFile.open(QIODevice::ReadOnly)) {
        tSystemError("failed to read file : {}", routesFile.fileName());
        return false;
    }

    int cnt = 0;
    QTextStream ts(&routesFile);
    while (!ts.atEnd()) {
        QString line = ts.readLine().simplified();
        ++cnt;

        if (!line.isEmpty() && !line.startsWith('#')) {
            if (!addRouteFromString(line)) {
                Tf::error("Error parsing route {} [line: {}]", line, cnt);
            }
        }
    }
    return true;
}


/*!
  Adds the route written in the \a line. Internal use only.
*/
bool TUrlRoute::addRouteFromString(const QString &line)
{
    QStringList items = line.simplified().split(' ');
    if (items.count() != 3) {
        Tf::error("Invalid directive, '{}'", line);
        return false;
    }

    // Trimm quotes
    items[1] = THttpUtility::trimmedQuotes(items[1]);
    items[2] = THttpUtility::trimmedQuotes(items[2]);
    const QString &path = items[1];

    if (path.contains(":params") && !path.endsWith(":params")) {
        Tf::error(":params must be specified as last directive.");
        return false;
    }

    TRoute rt;

    // Check method
    rt.method = directiveHash.value(items[0].toLower(), TRoute::RouteDirective::Invalid);
    if (rt.method == TRoute::RouteDirective::Invalid) {
        Tf::error("Invalid directive, '{}'", items[0]);
        return false;
    }

    // parse path
    rt.componentList = splitPath(path);
    rt.paramNum = rt.componentList.count(":param");
    rt.hasVariableParams = rt.componentList.contains(":params");

    for (int i = 0; i < rt.componentList.count(); ++i) {
        const QString &c = rt.componentList[i];
        if (c.startsWith(":")) {
            if (c != ":param" && c != ":params") {
                return false;
            }
        } else {
            rt.keywordIndexes << i;
        }
    }

    if (items[2].startsWith("/")) {
        // static file
        rt.controller = items[2].toUtf8();
    } else {
        // parse controller and action
        QStringList list = items[2].split(QRegularExpression("[#\\.]"));
        if (list.count() == 2) {
            rt.controller = list[0].toLower().toLatin1() + "controller";
            rt.action = list[1].toLatin1();
        } else {
            Tf::error("Invalid action, '{}'", items[2]);
            return false;
        }
    }

    _routes << rt;
    tSystemDebug("route: method:{} path:{}  ctrl:{} action:{} params:{}",
        (int)rt.method, (QLatin1String("/") + rt.componentList.join("/")), (const char*)rt.controller.data(),
        (const char*)rt.action.data(), rt.hasVariableParams);
    return true;
}


// Returns true if the path 'components' matches the one of the route
static bool matchesPath(const TRoute &route, const QStringList &components)
{
    // Too long or short?
    if (route.hasVariableParams) {
        if (components.length() < route.componentList.length() - 1) {
            return false;
        }
    } else {
        if (components.length() != route.componentList.length()) {
            return false;
        }
    }

    for (int idx : route.keywordIndexes) {
        if (components.value(idx) != route.componentList[idx]) {
            return false;
        }
    }
    return true;
}


// Returns the first route of the method or 'match', or a null pointer
static const TRoute *findRoute(const QList<TRoute> &routes, Tf::HttpMethod method, const QStringList &components)
{
    for (const auto &rt : routes) {
        if ((rt.method == TRoute::RouteDirective::Match || (int)rt.method == (int)method) && matchesPath(rt, components)) {
            return &rt;
        }
    }
    return nullptr;
}


/*!
  Returns the destination for the request of the \a method and the path
  \a components.

  A HEAD request is routed in the same way as GET, unless there is a route of
  \a head for the path.
*/
TRouting TUrlRoute::findRouting(Tf::HttpMethod method, const QStringList &components) const
{
    const TRoute *route = findRoute(_routes, method, components);

    if (method == Tf::HttpMethod::Head && (!route || route->method == TRoute::RouteDirective::Match)) {
        route = findRoute(_routes, Tf::HttpMethod::Get, components);
    }

    if (!route) {
        return TRouting() /* Not found routing info */;
    }

    // Generates parameters for action
    QStringList params = components;

    if (params.count() == 1 && params[0].isEmpty()) {  // means path="/"
        params.clear();
    } else {
        // Erases non-parameters
        QListIterator<int> it(route->keywordIndexes);
        it.toBack();
        while (it.hasPrevious()) {
            int idx = it.previous();
            params.removeAt(idx);
        }
    }

    TRouting routing(route->controller, route->action, params);
    routing.exists = true;
    return routing;
}


/*!
  Returns the methods of the routes for the path \a components in the format of
  the Allow header, such as "GET, HEAD, OPTIONS". If there is no route for the
  path, returns an empty string.

  HEAD is included if GET is, and OPTIONS is always included, because the
  framework responds to them without a route. The default routing and the static
  files aren't considered.
  \sa findRouting()
*/
QByteArray TUrlRoute::allowedMethods(const QStringList &components) const
{
    QByteArrayList methods;
    auto add = [&methods](const QByteArray &method) {
        if (!methods.contains(method)) {
            methods << method;
        }
    };

    for (const auto &rt : _routes) {
        if (!matchesPath(rt, components)) {
            continue;
        }

        if (rt.method == TRoute::RouteDirective::Match) {
            for (const char *method : {"GET", "HEAD", "POST", "PUT", "PATCH", "DELETE", "QUERY"}) {
                add(method);
            }
        } else {
            add(directiveHash.key(rt.method).toLatin1().toUpper());
            if (rt.method == TRoute::RouteDirective::Get) {
                add("HEAD");
            }
        }
    }

    if (!methods.isEmpty()) {
        add("OPTIONS");
    }
    return methods.join(", ");
}


static QString generatePath(const QStringList &components, const QStringList &params)
{
    QString ret = QLatin1String("/");
    int cnt = 0;
    for (auto &c : components) {
        if (c == QLatin1String(":param")) {
            ret += params.value(cnt++);
        } else if (c == QLatin1String(":params")) {
            ret += QStringList(params.mid(cnt)).join("/") + QLatin1Char('/');
            break;
        } else {
            ret += c;
        }
        ret += QLatin1Char('/');
    }

    if (ret.length() > 1) {
        ret.chop(1);
    }
    return ret;
}


/*!
  Returns the path of the route to the \a action of the \a controller with the
  arguments \a params. If there is no such route, returns an empty string.
*/
QString TUrlRoute::findUrl(const QString &controller, const QString &action, const QStringList &params) const
{
    if (_routes.isEmpty()) {
        return QString();
    }

    for (const auto &rt : _routes) {
        const QByteArray ctrl = controller.toLower().toLatin1() + "controller";
        const QByteArray act = action.toLower().toLatin1();

        if (rt.controller == ctrl && rt.action == act) {
            if ((rt.paramNum == params.count() && !rt.hasVariableParams)
                || (rt.paramNum <= params.count() && rt.hasVariableParams)) {
                return generatePath(rt.componentList, params);
            }
        }
    }

    return QString();
}


/*!
  Removes all the routes.
*/
void TUrlRoute::clear()
{
    _routes.clear();
}


/*!
  Splits the \a path by slashes and returns the components.
*/
QStringList TUrlRoute::splitPath(const QString &path)
{
    const QLatin1Char Slash('/');

    int s = (path.startsWith(Slash)) ? 1 : 0;
    int len = path.length();

    if (len > 1 && path.endsWith(Slash)) {
        --len;
    }
    return path.mid(s, len - s).split(Slash);
}

/*!
  \fn QList<TRoute> TUrlRoute::allRoutes() const
  Returns all the routes.
*/
