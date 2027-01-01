---
title: Web API
page_id: "050.060"
---

## Web API

Web API is an interface between systems on the Web, i.e., a protocol for passing data between them. By implementing this Web API, data can be passed to and from browsers and other softwares via HTTP or HTTPS.

Web APIs are freely implemented by service providers, and many cloud services offer Web APIs with a REST-style design concept and JSON data format.

## Scaffolding Web API

In TreeFrog, it's easy to generate Web API scaffolds to do CRUD data from a single table.  
For example, the following table exists.

```
sqlite> .schema blog
CREATE TABLE blog (id INTEGER PRIMARY KEY AUTOINCREMENT, title VARCHAR(20), body VARCHAR(200), created_at TIMESTAMP, updated_at TIMESTAMP, lock_revision INTEGER);
```

The following command creates a Web API scaffold for this table.

```
$ tspawn api blog
DriverType:   QSQLITE
DatabaseName: db/dbfile
HostName:
Database opened successfully
  created   models/sqlobjects/blogobject.h
  created   models/objects/blog.h
  created   models/objects/blog.cpp
  updated   models/models.pro
  created   models/apiblogservice.h
  created   models/apiblogservice.cpp
  updated   models/models.pro
  created   controllers/apiblogcontroller.h
  created   controllers/apiblogcontroller.cpp
  updated   controllers/controllers.pro
  updated   config/routes.cfg
```

Source files such as controller and service classes have been generated. The data format of the Web API created here is JSON.

Entry points of the Web API are defined in the controller `apiblogcontroller.h` as follows.

```
class T_CONTROLLER_EXPORT ApiBlogController : public ApplicationController {
    Q_OBJECT
public slots:
    void index();                    // Gets all entries
    void search();                   // Searches (to be implemented)
    void get(const QString &id);     // Gets one entry
    void create();                   // New registration
    void save(const QString &id);    // Saves (updates)
    void remove(const QString &id);  // Deletes one entry
};
```

The routes to these entry points are added to `config/routes.cfg`. A route isn't added if the file already has one for the same method and path.

```
get     /api/blog         ApiBlog.index
query   /api/blog         ApiBlog.search
post    /api/blog         ApiBlog.create
get     /api/blog/:param  ApiBlog.get
put     /api/blog/:param  ApiBlog.save
patch   /api/blog/:param  ApiBlog.save
delete  /api/blog/:param  ApiBlog.remove
```

The following URLs are also available, in which POST can also be used to update and delete.

```
/apiblog/index
/apiblog/get/(id)
/apiblog/create
/apiblog/save/(id)
/apiblog/remove/(id)
```

<span style="color: #b22222">**The generated Web API has no authentication.**</span> Anyone who can access the server can change the data. Check the user in `preFilter()` of the controller before you publish it. The session and the CSRF protection are disabled in the controller, because an API that doesn't use cookies needs neither of them. To call the API from the pages of logged-in users with the authentication by the session, change both functions `sessionEnabled()` and `csrfProtectionEnabled()` to return true. For details, see the chapter [security](/en/user-guide/security/index.html){:target="_blank"}.

## Check Web API

Build the source and start the server.

```
 $ make
 $ treefrog -e dev -d
```

Check the operation of the Web API with the curl command.

```
$ curl -sS http://localhost:8800/api/blog
{"data":[],"limit":50,"page":1,"total":0}
```

Since no data is registered, an empty list is retrieved.

The routes can be checked by the following command. See the [URL Routing](/en/user-guide/controller/url-routing.html) page for more information.

```
$ treefrog --show-routes
```

## Register, update and delete

Post JSON data to register one item. The status code is 201, and the header `Location` has the URL of the item.

```
$ curl -sS -i -X POST -H "Content-Type: application/json" -d '{"title":"Hello","body":"hello world"}'  http://localhost:8800/api/blog
HTTP/1.1 201 Created
Location: /api/blog/1
  :
{"data":{"body":"hello world","createdAt":"2022-05-25T16:39:02.142","id":1,"lockRevision":1,"title":"Hello","updatedAt":"2022-05-25T16:39:02.142"}}
```

Get, update and delete it by specifying the ID. The properties that aren't in the request are not changed by the update.

```
$ curl -sS http://localhost:8800/api/blog/1
$ curl -sS -X PUT -H "Content-Type: application/json" -d '{"title":"Hi","lockRevision":1}'  http://localhost:8800/api/blog/1
$ curl -sS -X DELETE http://localhost:8800/api/blog/1
```

If the `lockRevision` in the request differs from the current one, the item has been updated by another request, and the status code is 409. If it is omitted, the item is overwritten.

The list is divided into pages. Specify them by `page` and `limit`, whose default is 50 and maximum is 100.

```
$ curl -sS 'http://localhost:8800/api/blog?page=2&limit=20'
```

## Search

The QUERY method ([RFC 10008](https://www.rfc-editor.org/rfc/rfc10008.html)) is for a search whose conditions are in the request body. Only the minimum code is generated in `search()` of the service class `apiblogservice.cpp`: it returns the first 50 entries regardless of the conditions. Decide the format of the conditions, and add them to `criteria`. For example, if the body is `{"title":"Hello"}`:

```
TCriteria criteria;
criteria.add(BlogObject::Title, request.jsonData().object().value("title").toString());
```

```
$ curl -sS -X QUERY -H "Content-Type: application/json" -d '{"title":"Hello"}'  http://localhost:8800/api/blog
```

## Status codes

<div class="table-div" markdown="1">

| Status code | Meaning |
| ----------- | ------- |
| 200 | Successful |
| 201 | Created |
| 204 | Deleted. No body |
| 400 | The body isn't a JSON object, or the Content-Type isn't application/json |
| 404 | There is no such item |
| 405 | The method isn't supported by the URL |
| 409 | Updated by another request, or the primary key already exists |
| 422 | Invalid values |
| 500 | Error in the database |

</div><br>

An error is returned in the format of [RFC 9457](https://www.rfc-editor.org/rfc/rfc9457.html){:target="_blank"} (Problem Details), whose Content-Type is `application/problem+json`. `detail` is the description of the error. `errors` has the messages of the properties, and exists only if there are any; `pointer` is the position in the request body.

```
{"detail":"Invalid values","errors":[{"detail":"Required","pointer":"#/title"}],"status":422,"title":"Unprocessable Content","type":"about:blank"}
```

To return an error in this format from a controller you wrote, call `renderProblemDetails()`. The value of `status` is also set to the status code of the response.

```c++
renderProblemDetails({
    {"type", "about:blank"},
    {"title", "Conflict"},
    {"status", (int)Tf::StatusCode::Conflict},
    {"detail", "Updated by another request"},
});
```

The framework itself returns errors without executing the action or if it throws an exception, such as 404 for an unknown URL and 500. They are in the same format without `detail` and `errors`, but only if the client sends `Accept: application/json`; otherwise they are in HTML. See [Error Display](/en/user-guide/view/static-contents.html){:target="_blank"}.

## Validate the values

The properties that clients can set are listed in `writableProperties` in the service class `apiblogservice.cpp`. The values are not validated, so add the code to `create()` and `save()`.

```
if (values.value("title").toString().isEmpty()) {
    return error(Tf::StatusCode::UnprocessableContent, "Invalid values", {{"title", "Required"}});
}
```

## Restrict properties to be returned

In the source code after scaffolding, all data in the DB record columns were returned, but here try to restrict the returned data (properties).

Edit the service class `apiblogservice.cpp`.

```
ApiBlogService::Response ApiBlogService::index(const THttpRequest &request)
{
     :
    QJsonObject json {
        {"data", tfConvertToJsonArray(list, {"id", "title", "body"})},  // ← here
     :
}

ApiBlogService::Response ApiBlogService::get(int id)
{
     :
    return {Tf::StatusCode::OK, {{"data", model.toJsonObject({"id", "title", "body"})}}};  // ← here
}
```

After the build, a curl command confirms that only the specified properties were returned.

```
$ curl -sS http://localhost:8800/api/blog
{"data":[{"body":"hello world","id":1,"title":"Hello"}],"limit":50,"page":1,"total":1}

$ curl -sS http://localhost:8800/api/blog/1
{"data":{"body":"hello world","id":1,"title":"Hello"}}
```

## Authentication with a Bearer token

A Bearer token ([RFC 6750](https://www.rfc-editor.org/rfc/rfc6750.html){:target="_blank"}) is sent in the `Authorization` header of each request. The framework provides these two functions; the format, the storage and the verification of the token are up to the application.

- `bearerToken()` of the request returns the token in the `Authorization: Bearer` header, or an empty value if there is no valid one.
- `renderUnauthorized()` of the controller returns the status code 401 with the `WWW-Authenticate` header.

The following is an example that issues a random string as the token. The user model class `User` in [Authentication](/en/user-guide/helper-reference/authentication.html){:target="_blank"} is used.

First, create a table of the tokens, a model and a controller. `expires_at` is the time in seconds since 1970; use BIGINT instead of INTEGER in PostgreSQL and MySQL.

```sql
 > CREATE TABLE api_token ( token_hash VARCHAR(64) PRIMARY KEY, username VARCHAR(128) NOT NULL, expires_at INTEGER NOT NULL );
```

```
 $ tspawn model api_token
 $ tspawn controller apilogin create
```

Add two functions to the class `ApiToken`. Only the hash of the token is saved, so that the tokens can't be used even if the database leaks.

models/objects/apitoken.h

```c++
    static QByteArray issue(const QString &username);
    static ApiToken authenticate(const QByteArray &token);
```

models/objects/apitoken.cpp

```c++
#include <QCryptographicHash>
#include <QRandomGenerator>

static QString hashToken(const QByteArray &token)
{
    return QCryptographicHash::hash(token, QCryptographicHash::Sha256).toHex();
}

// Returns a new token, which can't be read from the database afterwards
QByteArray ApiToken::issue(const QString &username)
{
    quint32 random[8];  // 256 bits
    QRandomGenerator::system()->fillRange(random);
    const QByteArray token = QByteArray((const char *)random, sizeof(random)).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const auto expiresAt = QDateTime::currentSecsSinceEpoch() + 30 * 24 * 3600;  // 30 days

    const auto model = ApiToken::create(hashToken(token), username, expiresAt);
    return model.isNull() ? QByteArray() : token;
}

// Returns a null object if the token is unknown or has expired
ApiToken ApiToken::authenticate(const QByteArray &token)
{
    if (token.isEmpty()) {
        return ApiToken();
    }
    const auto model = ApiToken::get(hashToken(token));
    return (model.expiresAt() > QDateTime::currentSecsSinceEpoch()) ? model : ApiToken();
}
```

Implement the action that returns a token to an authenticated user. Include `objects/apitoken.h` and `objects/user.h`, and override `sessionEnabled()` and `csrfProtectionEnabled()` to return false in the header, as in the generated `ApiBlogController`.

```c++
void ApiloginController::create()
{
    const QJsonObject json = request().jsonData().object();
    const auto user = User::authenticate(json["username"].toString(), json["password"].toString());
    if (user.isNull()) {
        renderUnauthorized();
        return;
    }
    const QByteArray token = ApiToken::issue(user.username());
    renderJson(QJsonObject {{"token", QString::fromLatin1(token)}});
}
```

Add the route to *config/routes.cfg*.

```
post /api/login  Apilogin.create
```

Check the token in `preFilter()` of the API. Declare `bool preFilter() override;` in the header.

```c++
bool ApiBlogController::preFilter()
{
    const auto token = ApiToken::authenticate(request().bearerToken());
    if (token.isNull()) {
        renderUnauthorized();
        return false;
    }
    return true;
}
```

`token.username()` is the name of the user. If the user has no permission, return `renderErrorResponse(Tf::StatusCode::Forbidden)`, whose status code is 403, instead of 401. To log out, remove the token by `token.remove()`.

```
$ curl -sS -X POST -H "Content-Type: application/json" -d '{"username":"alice","password":"secret"}'  http://localhost:8800/api/login
{"token":"XsXLxBDcBgHeDaf8x6mStZIotWMZE8K1z3eGGysw8kU"}

$ curl -sS -H "Authorization: Bearer XsXLxBDcBgHeDaf8x6mStZIotWMZE8K1z3eGGysw8kU"  http://localhost:8800/api/blog
{"data":[],"limit":50,"page":1,"total":0}

$ curl -sS -i -H "Accept: application/json"  http://localhost:8800/api/blog
HTTP/1.1 401 Unauthorized
WWW-Authenticate: Bearer realm="api"
  :
{"status":401,"title":"Unauthorized","type":"about:blank"}
```

- Anyone who has a token can use it. Use HTTPS, and don't write tokens to logs or URLs.
- To use JWTs issued by an external service, pass the value of `bearerToken()` to a library for JWT. The framework doesn't verify them.

## Call from a page of another origin (CORS)

By default, browsers don't allow the pages of other origins to read the responses of the API. An origin is the combination of the scheme, the host and the port, so `http://localhost:5173` and `http://localhost:8800` are different origins. To allow it, specify the origins in *config/application.ini* and restart the server.

```
Cors.AllowedOrigins="https://www.example.com, http://localhost:5173"
```

<div class="table-div" markdown="1">

| Setting | Default | Meaning |
| ------- | ------- | ------- |
| Cors.AllowedOrigins | (empty) | Origins whose pages can read the responses, or `*` for all. If empty, CORS is disabled |
| Cors.AllowedHeaders | Content-Type, Authorization | Request headers that the pages can send |
| Cors.ExposedHeaders | (empty) | Response headers that scripts can read in addition to the basic ones, such as `Location` |
| Cors.AllowCredentials | false | Allows requests with cookies. It can't be used with `*` |
| Cors.MaxAge | 600 | Seconds during which browsers can cache the result of the preflight request |

</div><br>

The settings apply to the whole application, including the error responses and the static files. Origins are compared as a whole: write them without a path or a trailing `/`, and wildcards such as `https://*.example.com` can't be used. The framework answers the preflight request, which is the OPTIONS request sent by browsers in advance, without calling `preFilter()` or the action.

- <span style="color: #b22222">**CORS is not an access control.**</span> The requests from other origins reach the server and may be processed; only reading the responses is prevented. Authentication and the CSRF protection are still necessary.
- The session cookie is sent within the same site, for example from `app.example.com` to `api.example.com`, but not from another site.

## Summary

We were able to generate simple Web API by scaffolding.

In real cases, this scaffolding-built implementation will not be sufficient. For example, it may retrieve data from two or more tables and return hierarchical JSON data. In such a case, please modify the service class and other classes and implement accordingly.
