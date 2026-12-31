![TreeFrog Framework](docs/assets/images/header2.png)

# Small but Powerful and Efficient

[![ActionsCI](https://github.com/treefrogframework/treefrog-framework/actions/workflows/actions.yml/badge.svg?branch=develop)](https://github.com/treefrogframework/treefrog-framework/actions/workflows/actions.yml)
[![CodeQL](https://github.com/treefrogframework/treefrog-framework/actions/workflows/codeql-analysis.yml/badge.svg)](https://github.com/treefrogframework/treefrog-framework/actions/workflows/codeql-analysis.yml)
[![License](https://img.shields.io/badge/License-BSD%203--Clause-blue.svg)](https://opensource.org/licenses/BSD-3-Clause)
[![Release](https://img.shields.io/github/v/release/treefrogframework/treefrog-framework.svg)](https://github.com/treefrogframework/treefrog-framework/releases)
[![Docker image](https://img.shields.io/badge/Docker-image-blue.svg)](https://hub.docker.com/r/treefrogframework/treefrog/)

TreeFrog Framework is a high-speed and full-stack web application framework
based on C++ and Qt, which supports HTTP and WebSocket protocol. Web
applications can run faster than that of lightweight programming language.
In application development, it provides an O/R mapping system and template
system on an MVC architecture, aims to achieve high productivity through the
policy of convention over configuration.

## Features

- High performance - Application server engine of C++, with asynchronous I/O by
  io_uring on Linux
- REST API server - JSON APIs with Bearer tokens, CORS, standard error format
  (RFC9457) and QUERY method
- O/R mapping - Conceals complex and troublesome database accesses
- Template system - ERB-like template engine, and Vite + Vue for front ends
- Supported databases - MySQL, MariaDB, PostgreSQL, SQLite, ODBC, MongoDB, Redis,
  Memcached, etc.
- WebSocket support - Providing full-duplex communications channels
- Generator - Generates scaffolds of web pages, Vite + Vue and REST APIs from
  database tables
- Various response types - JSON, XML and CBOR
- Multi-platform - Same source code can work on Windows, macOS and Linux
- OSS - New BSD License

## Requirements

TreeFrog uses the qt qmake build system.

## Web Site

https://www.treefrogframework.org/

## Releases

https://github.com/treefrogframework/treefrog-framework/releases

## API Reference

https://api-reference.treefrogframework.org/annotated.html

## Forum

Discussion group for TreeFrog Framework:
https://groups.google.com/forum/#!forum/treefrogframework

## Docker Images

https://hub.docker.com/r/treefrogframework/treefrog/

```
  $ docker pull treefrogframework/treefrog
```

Docker files are stored in the 'dockerfiles' directory of the 'docker' branch, [here](https://github.com/treefrogframework/treefrog-framework/tree/docker/dockerfiles).

## MongoDB communication

TreeFrog Framework uses the 10gen-supported C driver to communicate with the
MongoDB server. The source code of the driver is included in this package.
See the README also.
