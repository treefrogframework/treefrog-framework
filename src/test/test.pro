TEMPLATE = subdirs
CONFIG  += testcase
SUBDIRS  = htmlescape httpheader htmlparser
SUBDIRS += mailmessage multipartformdata  smtpmailer viewhelper paginator
SUBDIRS += fieldnametovariablename rand urlrouter urlrouter2
SUBDIRS += buildtest stack queue forlist criteria forwarded
SUBDIRS += jscontext compression sqlitedb sqlquery dbenvironment url malloc
SUBDIRS += sharedmemory sharedmemoryhash sharedmemorymutex tcpsocket
SUBDIRS += backgroundprocess
unix {
  SUBDIRS += redis memcached mongodb
}
linux-* {
  SUBDIRS += uringserver threadserver
}

fwtests.target = test
fwtests.commands = make check
QMAKE_EXTRA_TARGETS += fwtests
