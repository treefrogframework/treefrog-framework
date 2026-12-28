---
title: Cooperation with the Reserve Proxy Server
page_id: "140.0"
---

## Cooperation with the Reverse Proxy Server

The TreeFrog Framework provides an application server (AP server) to send back a dynamic created content for an inidvidual request. As previously mentioned, the application server also functions as a Web server, so you can also process static content. As for the Web server role, we have specialized it in one function only for an high speed respond of static content.

As it stands, this is sufficient for small and medium-sized Web sites. However, when making a large Web site system, in order to achieve stable operation and load balance it becomes necessary to use a Web server (reverse proxy) system such as *nginx* or* Apache*.<br>
Also, if you want to work with compression response and SSL, you must set up a Web server separately.

##### In brief: For large scale sites, set up a Web server.

<div class="center aligned" markdown="1">

**Server-side Roles**

</div>

<div class="table-div" markdown="1">

| Server                     | Role                                                                              |
|----------------------------|-----------------------------------------------------------------------------------|
| Web server (Reverse proxy) | Load balancing, encryption, compression, caching,sending static contents and etc. |
| AP server (TreeFrog)       | Generating and sending dynamic contents (static contents)                         |
| DB server (RDB)            | Data store, persistence                                                           |

</div><br>

I'll not go into detail about the reverse proxy configuration for Apache and nginx, since a great deal of information is readily available on the internet.<br>
The basic idea is that reverse proxy listens to port 80 with requests being transferred to the application server as they are received. Of course, the application server should be assigned a port number that does not duplicate other services. Use the *ListenPort* parameter in the *application.ini* file to set the port number.

If you run your application server and reverse proxy on the same host, you can use the UNIX domain socket connection to them. The advantages of using the UNIX domain socket are that its overhead is less than the TCP socket and cannot be connected to an external host. This can make you feel a little bit more secure.

For settings corresponding to the UNIX domain socket server application, perform the ListenPort parameters as follows:

```
 ListenPort=unix:/tmp/foo
```

- Please change the file name as necessary.

For example, in order to make a reverse proxy to a UNIX domain socket in nginx, add the following entry:

```
upstream backend {
    server unix:/tmp/foo;
}
server {
    listen 80;
    server_name localhost;
    location / {
        proxy_pass        http://backend;
    }
}
```

Then all you should need to do is to save the setting.<br>
Start the AP server and then the Web server, then try to visit it from the browser to be sure if it is working correctly. If it doesn't work properly, try looking for the reason and checking the access log.

## Getting the IP address of the client

Behind a reverse proxy, the peer of the connection is the proxy. The information about the original client is obtained from the HTTP header that the proxy adds. For example, it's useful for the following:

- IP address of the client: limiting failed logins, restricting access to administration pages, and recording operations
- Scheme, such as `https`: redirecting from HTTP to HTTPS
- Host name: creating absolute URLs for emails

Set the name of the header and the IP addresses of the proxies in the application.ini file.

```
 ForwardedHeader=X-Forwarded-For
 TrustedProxyServers=192.168.0.10, 192.168.0.11
```

Specify either `Forwarded` (RFC 7239) or `X-Forwarded-For` for `ForwardedHeader`. The other header is ignored. Neither header is used for a request sent from an address that isn't in `TrustedProxyServers`.

- Be sure to specify the header that the proxy really adds. Some proxies, such as nginx with its default settings, pass on the `Forwarded` header sent by the client as it is. If you specify `Forwarded` in this case, clients can spoof their IP address.

The following is an example of adding the X-Forwarded-For header in nginx.

```
    location / {
        proxy_set_header  X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_pass        http://backend;
    }
```

Get the values in a controller as follows. The access log also shows this IP address.

```c++
QHostAddress address = httpRequest().originatingClientAddress();
QByteArray scheme = httpRequest().originatingScheme();  // such as "https"
QByteArray host = httpRequest().originatingHost();
```

`originatingScheme()` returns the `proto` value of the `Forwarded` header, or an empty value if there is none. `originatingHost()` returns the `host` value, or the value of the Host header if there is none. `X-Forwarded-Proto` and `X-Forwarded-Host` aren't supported, so the scheme is available only if `ForwardedHeader=Forwarded` is set.

- The host name is a value that the client can specify freely. Before using it, for example to create a URL, make sure that it's one of the host names you allow.
