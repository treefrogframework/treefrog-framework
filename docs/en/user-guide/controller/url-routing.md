---
title: URL Routing
page_id: "050.030"
---

## URL Routing

The URL Routing is the mechanism that determines the action to call for a requested URL. When a request is received from a browser, the URL checks for correspondence with the routing rules and, where applicable, the defined action will be called. If no action has been specifically determined, action by the default rule is invoked.

Here is a little reminder of those default rules:

```
 /controller-name/action-name/argument1/argument2/...
```

Let's look at customizing the routing rules.<br>
The routing definition is written in the *config/routes.cfg* file. For each entry, the directives, path and an action are written side by side on a single line. The directive is one of *get*, *head*, *post*, *put*, *patch*, *delete*, *query*, *options* and *match*, which means any method.
In addition, a line that begins with '#' is considered to be a comment line.

Here's an example:

```
 match  /index  Merge.index
```

In this case, if the browser requests '/index' either by POST method or GET method, the controller will respond with the *index* action of the *Merge* controller.

The next case is where the get directives have been defined:

```
 get  /index  Merge.index
```

In this case, routing will be carried out only when the '/index' is requested with the GET method. If the request is made by the POST method, the action isn't called by this route.

Similarly, if you specify a post directive, it is only valid for POST method requests. A request by the GET method isn't routed.

```
 post  /index  Merge.index
```

The following is about how to pass arguments to the action. Suppose you have defined the following entries as routing rules:

```
 get  /search/:params  Searcher.search
```

It's important to use the keyword ':params'.<br>
In the case of */search/foo*, when the request is made with the GET method, a search action with one argument is called to the *Searcher* controller. The "foo" in the argument is passed.
Similarly with /search/foo/bar. Following this request, a search action with two arguments ("foo" and "bar") is called.

```
 /search/foo    ->   Call search("foo") of SearcherController
 /search/foo/bar ->  Call search("foo", "bar") of SearcherController
```

## HTTP methods

- **HEAD**: a request is routed to the same action as GET, and the server sends only the header of the response. Write a route of *head* only to call another action.
- **QUERY** ([RFC 10008](https://www.rfc-editor.org/rfc/rfc10008.html)): for a search whose conditions are in the request body. As it is a safe method like GET, the CSRF token isn't checked; don't change data in the action. The format of the conditions isn't defined by the RFC or the framework; decide it in the application. A request without the `Content-Type` header is rejected with 400 (Bad Request).
- **OPTIONS**: the server responds with 204 (No Content) and the methods of the routes in the `Allow` header. If you need another response, write a route of *options*.

If the path is in the routes but the method isn't, the server responds with 405 (Method Not Allowed) and the `Allow` header.

```
$ curl -i -X DELETE http://localhost:8800/search/foo
HTTP/1.1 405 Method Not Allowed
Allow: GET, HEAD, OPTIONS
  :
```

However, if the URL also matches an action by the default rule or a static file, that is used. For example, even if there is only a route of *post* for `/blog/create`, GET of `/blog/create` calls the *create* action of the *Blog* controller. When an action must be called only by a certain method, check `request().method()` in the action.

## Characters in the arguments

The arguments of an action are decoded after the path is split by `/`. For example, `/blog/show/a%2Fb` passes `a/b` as one argument. `url()` and `urla()` encode the arguments, so don't encode them in advance.

<span style="color: #b22222">**An argument may contain `/` and `..`.**</span> If you use it as a file name, check it first, or a client could read files in other directories.

## Show Routing

After building the app, the following command shows the current routing information.
```
 $ treefrog --show-routes
 Available controllers:
   match   /blog/index  ->  blogcontroller.index()
   match   /blog/show/:param  ->  blogcontroller.show(id)
   match   /blog/create  ->  blogcontroller.create()
   match   /blog/save/:param  ->  blogcontroller.save(id)
   match   /blog/remove/:param  ->  blogcontroller.remove(id)
```
