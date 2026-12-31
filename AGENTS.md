# AGENTS.md

Guide for AI coding agents working on **TreeFrog Framework itself** (the C++
library and its tools). For applications built with TreeFrog, see
`defaults/app.agents.md`, which `tspawn new` copies to a new application as
`AGENTS.md`.

TreeFrog is a full-stack web framework in C++20 on Qt 6, built with qmake.

## Layout

| Path | Contents |
|------|----------|
| `src/` | The library `libtreefrog`. `src/corelib.pro` lists every source file |
| `src/test/` | Unit tests, one directory for each test program |
| `include/` | Forwarding headers for applications (`TCache` includes `tcache.h`) |
| `tools/tfmanager` | `treefrog` command: starts and watches the server processes |
| `tools/tfserver` | `tadpole`: the application server process |
| `tools/tspawn` | Generator of applications and scaffolds |
| `tools/tmake` | Converter from templates (ERB) to C++ |
| `defaults/` | Files that `tspawn` copies to new applications |
| `docs/` | Web site and user guide (Jekyll), in `en`, `ja` and `ch` |
| `3rdparty/` | Bundled libraries. Don't modify |

`tools/tspawn/defaults/` is a generated copy. Edit `defaults/` instead.

## Build

```sh
./configure --prefix=$HOME/treefrog         # omit --prefix for /usr
make -j4 -C src   && make -C src install    # sudo for a system directory
make -j4 -C tools && make -C tools install
```

- The tools are compiled against the *installed* headers and library, so install
  `src` before building `tools`.
- `configure` recompiles the libraries in `3rdparty/` and rewrites the paths in
  `defaults/appbase.pri`. Don't commit that rewrite.
- The build is in release mode. Add `--enable-debug` only to debug the library.
- After changing only `src/*.cpp` or `*.h`, `make -C src` is enough.
- Ask before installing to a system directory; it replaces the TreeFrog in use.

## Test

The tests link to the library in `src/`, so build `src` first.

```sh
cd src/test/criteria && qmake6 && make && ./criteria   # one test
src/test/testall.sh                                    # all; cleans and rebuilds
```

- `redis`, `memcached`, `mongodb` and `sqlquery` (PostgreSQL, MySQL) need the
  servers. Check whether a test was skipped before saying that it passed.
- `tools/test/` has the tests of the installed tools, scripts named as their
  directories: `serverstop` (stopping the servers) and `releasetest` (generates
  and builds applications). Set `LD_LIBRARY_PATH` to `src` to use the library in it.
- For a bug fix, add a test that fails first, then fix the bug.
- Add a new test directory to `SUBDIRS` in `src/test/test.pro`. Headers shared by
  tests are in `src/test/common/`.

## Code map

- Request: application server → `TActionContext` → `TUrlRoute` → controller
  (`TActionController`) → view (`TActionView`) → response.
- Servers (MPM), chosen by `MultiProcessingModule` in `application.ini`:
  - `thread`: `tthreadapplicationserver_*`, `tactionthread`. All platforms
  - `uring`: `turingserver_linux`, `turingcoroutine`, `turingawaiter`. Linux
  - `epoll`: `tmultiplexingserver_linux`, `tepoll*`. Linux. Deprecated and
    no longer supported: don't add features or fix bugs, including security
    ones. Only keep it compiling, and keep its settings in `application.ini`
- SQL: `TSqlObject` and `TSqlORMapper` → `TCriteriaConverter` → `TSqlQuery`.
  Connections belong to `TSqlDatabasePool`.
- KVS: `TRedis`, `TMemcached`, `TMongoQuery` → `t*driver` → `TKvsDatabasePool`.
  The drivers of Redis and memcached use `TTcpSocket`, which doesn't depend on
  the sockets of Qt.
- Scaffolds: `TemplateSystem` in an application's `development.ini` selects the
  view and service generators in `tools/tspawn`: `erbgenerator`,
  `vueerbgenerator` and `vueservicegenerator` (Vue from a CDN; deprecated),
  `vitevuegenerator` and `vitevueservicegenerator` (Vite and `.vue` files).
  `tspawn api` uses `apicontrollergenerator` and `apiservicegenerator`.
- REST API: CORS is `TCorsPolicy`, and error responses in JSON (RFC 9457) are
  created in `TActionContext`. Both apply to all the servers.
- Platform code is in files with the suffix `_linux`, `_unix`, `_macx`, `_win`,
  `_freebsd` or `_qt`, selected in `src/corelib.pro`.

## Rules

- Format: `.clang-format` and `.editorconfig` (4 spaces; a function's opening
  brace is on its own line). Don't reformat lines unrelated to the change.
- Keep Linux, macOS, Windows and FreeBSD compiling. Put OS-specific calls in the
  platform files, not in common code.
- Don't rename, remove or change the meaning of public API without agreement.
  Adding a member variable to an exported class breaks binary compatibility.
- Don't add a function if the code fits in an existing one with a comment.
- A new class needs `src/corelib.pro`, and if public, a header in `include/`
  and an export macro (`T_CORE_EXPORT`).
- A new file for generated applications needs `defaults/`,
  `tools/tspawn/tspawn.pro` (install) and `filePaths` in
  `tools/tspawn/main.cpp`.
- Actions run on several threads at once, and also in several processes if
  `MaxAppServers` is more than 1. Protect static data.
- A pooled KVS connection is used by one thread after another. Don't use classes
  tied to a thread or its event loop, such as `QTcpSocket`, in the drivers.
- In the `uring` server, don't block in the coroutines of the event loop.
- PostgreSQL and MySQL use their own `PREPARE`/`EXECUTE` through
  `TSqlDriverExtension`; the others, such as SQLite, use `QSqlQuery`. The
  extension is `nullptr` for the latter. Test both paths.

## Documentation

- API comments are Doxygen (`/*! ... */`), mainly in the `.cpp` files. Update
  them in the same commit as the behavior. Write what the code doesn't show:
  intent, limits, ownership, thread safety and differences between databases.
- If a comment and the code disagree, find out which is intended; don't assume
  that the comment is right.
- Update `docs/en` and `docs/ja` when a feature for applications changes.
- The list of features is in `README.md` and `docs/{en,ja,ch}/index.md`. Keep them
  the same. `docs/index.md` is a symbolic link to `docs/en/index.md`.
