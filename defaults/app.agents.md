# AGENTS.md

Guide for AI coding agents working on this web application. It is built with
[TreeFrog Framework](https://www.treefrogframework.org/), a full-stack MVC
framework in C++20 on Qt 6. Edit this file to add the rules of the project.

TreeFrog is not Rails or Django. Don't guess API names; look them up:

- Headers: the include directory of TreeFrog, such as `/usr/include/treefrog`
- API reference: https://api-reference.treefrogframework.org/annotated.html
- User guide: https://www.treefrogframework.org/en/user-guide/
- Detailed behavior: the comments in `src/*.cpp` on GitHub, which the headers
  don't have. Use the tag of the installed version (`treefrog -v`), such as
  https://github.com/treefrogframework/treefrog-framework/tree/v2.13.0/src

## Layout

| Path | Contents |
|------|----------|
| `controllers/` | Controllers, WebSocket endpoints, mailers |
| `models/` | Services (`*service.cpp`): the business logic |
| `models/objects/` | Models, used by services and views |
| `models/sqlobjects/` | O/R mapping classes, one for each table |
| `views/<controller>/<action>.erb` | Templates, in lower case |
| `views/layouts/`, `views/partial/` | Layouts and partial templates |
| `frontend/` | Vite project with the Vue components, only for `vite+vue` |
| `helpers/` | Validators and shared classes |
| `config/` | `application.ini`, `database.ini`, `routes.cfg`, and others |
| `public/` | Static files |
| `sql/` | SQL files for `TSqlQuery::load()` |

Generated, so don't edit: `lib/`, `views/_src/*.cpp`, `Makefile`, `build/`.

## Commands

Run them in the application root directory.

```sh
qmake -r CONFIG+=debug && make -j4   # build (first time)
make -j4                             # build
treefrog -d -e dev                   # start in the background, port 8800
treefrog -k stop                     # stop
treefrog -k restart                  # restart, required after a build
treefrog --show-routes               # URLs and actions
tspawn --show-tables                 # tables in the database
```

`-e` selects the section of `config/database.ini`: `dev`, `test` or `product`.
The generators read `dev`. With CMake: `cmake -S . -B build
-DCMAKE_BUILD_TYPE=Debug && cmake --build build`.

Generators; create the table before the ones that take a table name:

```sh
tspawn scaffold blog              # model, service, controller and views
tspawn model blog                 # model and service
tspawn api blog                   # model, and REST API of JSON at /api/blog
tspawn controller home index      # controller with the actions
tspawn validator blog             # form validator
tspawn websocket chat             # WebSocket endpoint
```

- They update the `.pro` files. Add a file created by hand to `HEADERS` or
  `SOURCES` in the `.pro` file of its directory. A new `.erb` needs only `make`.
- They ask before overwriting an edited file, and `tspawn delete` asks before
  removing. Check the edits of the file before answering yes.
- After changing a table, run `tspawn sqlobject <table>`, then update the model
  in `models/objects/`.

## Request handling

`/blog/show/1` calls `BlogController::show("1")`, without any entry in
`config/routes.cfg`. Public slots of a controller are the actions, and so are
open to the web. Arguments are `const QString &`.

With routes, HEAD (by the `get` route), OPTIONS and 405 are handled by the
framework; don't write actions for them. A route of `post` doesn't stop GET if
the URL also matches `/controller/action`.

```cpp
void BlogController::show(const QString &id)   // controllers/blogcontroller.cpp
{
    service.show(id.toInt());
    render();                                  // views/blog/show.erb
}

void BlogService::show(int id)                 // models/blogservice.cpp
{
    auto blog = Blog::get(id);
    texport(blog);                             // passes the variable to the view
}
```

```erb
<%#include "objects/blog.h" %>
<% tfetch(Blog, blog); %>
<h1><%= blog.title() %></h1>
<%== linkTo("Back", urla("index")) %>
```

- Keep controllers thin; write the logic in services.
- Call `render()`, `redirect()`, `renderJson()` or the like once in an action.
- `texport(x)` takes a variable, not an expression; its name is the key.
  `tfetch(Type, x)` declares the variable, so call it once in a template.
- `tflash(x)` passes a variable to the page after `redirect()`.
- Keep the last line `T_DEFINE_CONTROLLER(...)` of controllers and endpoints.
- To pass your own class to views, add `Q_DECLARE_METATYPE(Class)` to the header.
- A service is a static object shared by threads. Don't keep the state of a
  request in its members or in static variables.
- Input: `request().formItems("blog")` for `blog[title]`,
  `request().queryItemValue("q")`, `request().jsonData()`.
- Arguments of actions can contain `/` and `..`. Check them before using them as
  file names.

`tspawn api` adds the routes to `config/routes.cfg`. The generated API has no
authentication: check the user in `preFilter()`, for example with
`request().bearerToken()` and `renderUnauthorized()`. Its values aren't validated
either: add the checks to `create()` and `save()` of the service. `search()`
(`QUERY /api/blog`) ignores the conditions in the body until you implement them.
Return errors of an API by `renderProblemDetails()` (RFC 9457).

To allow pages of other origins to call the API, set `Cors.AllowedOrigins` in
`config/application.ini`. CORS isn't an access control.

## UI with Vue.js

`tspawn scaffold` can generate the UI in Vue 3. `TemplateSystem` in
`config/development.ini` selects what it generates; `tspawn new <app> --template
<value>` sets it for a new application:

- `erb`: HTML on the server, without Vue
- `vite+vue`: `.erb` and the components
  `frontend/src/components/Blog{Index,Show,Create,Save}.vue`. For a richer UI

Changing it affects only the files generated later, so both can be used in one
application. The value `vue` is deprecated; don't use it.

With `vite+vue`, each page is still an action (MPA): no SPA router or Web API is
needed. The service passes the data as JSON, and the component receives its keys
as props. Forms are sent by an ordinary POST with `authenticity_token`.

```cpp
QJsonObject props {{"items", Blog::getAllJson()}};   // models/blogservice.cpp
texport(props);
```

```erb
<% tfetch(QJsonObject, props); %>
<%== viteTags("src/main.js") %>  <%# in the head element %>
<%== vueComponent("BlogIndex", props) %>  <%# in the body element %>
```

`tspawn new <app> --template vite+vue` creates `frontend/` by `yarn create vite`
and installs the packages by `yarn`, so it needs Node.js, Yarn and the network.
Run `yarn` in `frontend/` if it has no `node_modules/`, such as after `git clone`.
`src/main.js`, which mounts the components, and `vite.config.js` are those for
TreeFrog. For an application created without them, see
https://www.treefrogframework.org/en/user-guide/view/vite+vue.html

- Development: run `yarn dev` in `frontend/` (port 5173) with `treefrog -e dev -r`
  (no `-r` on Windows). Without `yarn dev`, the pages are blank.
  A change of `.vue` needs no build; a change of C++ or `.erb` needs `make`.
- Otherwise: `yarn build` in `frontend/`, then restart the server. It writes to
  `public/assets/` and `public/.vite/`, so don't edit them.
- `frontend/src/types/Blog.ts` is the type of the JSON of a model. After a change
  of the columns, `tspawn scaffold` and `tspawn model` overwrite it without
  asking, but never the existing components, so edit those in
  `frontend/src/components/` by hand.
- To add a page, add the action, an `.erb` with the three lines above, and the
  component in `frontend/src/components/`.
- `curl` shows only the JSON of the props. Check the display in a browser.

## Database

```cpp
TSqlORMapper<BlogObject> mapper;
mapper.orderBy(BlogObject::CreatedAt, Tf::DescendingOrder).limit(20);
mapper.find(TCriteria(BlogObject::Title, TSql::Like, "Qt%"));
for (const auto &obj : mapper) { /* ... */ }

TSqlQuery query;
query.prepare("SELECT title FROM blog WHERE id > ?");
query.addBind(10);
query.exec();
while (query.next()) { /* query.value(0) */ }
```

- Use `?` for placeholders. Named ones (`:id`) don't work on PostgreSQL and
  MySQL.
- Don't open connections. The framework manages them, and runs each action in a
  transaction: committed at the end, rolled back by `rollbackTransaction()` in
  the controller or by an exception.
- Columns with these names are set automatically: `created_at`, `updated_at`,
  and `lock_revision` (integer, optimistic locking).

## Security

- `<%= x %>` escapes HTML. `<%== x %>` doesn't; use it only for HTML made by
  helpers such as `linkTo()`, never for input. This is the opposite of eRuby.
- Bind values to SQL; don't concatenate input.
- Change data only by POST or the like. Check `request().method()`.
- Make forms with `formTag()`, which adds the CSRF token. The check works
  if `EnableCsrfProtectionModule=true` in `config/application.ini`, or in the
  controllers whose `csrfProtectionEnabled()` returns true.
- Validate input on the server with a `TFormValidator`.
- Don't publish `Session.Secret` or the passwords in `config/`.

## Checking the work

1. Build without errors, restart the server and request the page with `curl`.
2. Read `log/app.log` (application), `log/treefrog.log` (framework) and
   `log/query.log` (SQL). Write logs with `Tf::debug("id: {}", id)`.

Unit tests use Qt Test with `#include <TfTest/TfTest>` and `TF_TEST_MAIN(Class)`,
in `test/<name>/`. They connect to the `test` section of `config/database.ini`;
set a database that may be modified. Example of `test/blog/testblog.pro`:

```qmake
TARGET = testblog
CONFIG += console debug c++20
CONFIG -= app_bundle
QT += network sql qml testlib
QT -= gui
DEFINES += TF_DLL
INCLUDEPATH += ../.. ../../models ../../helpers
LIBS += -L../../lib -lmodel -lhelper
include(../../appbase.pri)
SOURCES = testblog.cpp
```

Run it in that directory, with links to `config` (and `db` for SQLite):

```sh
ln -s ../../config config; ln -s ../../db db
qmake && make && LD_LIBRARY_PATH=../../lib ./testblog
```
