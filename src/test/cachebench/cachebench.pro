include(../test.pri)
TARGET = cachebench
SOURCES = main.cpp

# LMDB is optional. Install the development package (e.g. liblmdb-dev),
# or give the paths:
#   qmake LMDB_INCDIR=/path/to/include LMDB_LIBS=/path/to/liblmdb.so
!isEmpty(LMDB_INCDIR) {
  INCLUDEPATH += $$LMDB_INCDIR
  LIBS += $$LMDB_LIBS
  DEFINES += TF_HAVE_LMDB
} else:packagesExist(lmdb) {
  CONFIG += link_pkgconfig
  PKGCONFIG += lmdb
  DEFINES += TF_HAVE_LMDB
}
