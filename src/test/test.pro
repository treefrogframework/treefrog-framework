TEMPLATE = subdirs
CONFIG  += testcase
SUBDIRS  = backgroundprocess
SUBDIRS += buildtest
SUBDIRS += compression
SUBDIRS += configthreads
SUBDIRS += criteria
SUBDIRS += dbenvironment
SUBDIRS += fieldnametovariablename
SUBDIRS += filesession
SUBDIRS += cookiesession
SUBDIRS += forlist
SUBDIRS += forwarded
SUBDIRS += hmac
SUBDIRS += htmlescape
SUBDIRS += htmlparser
SUBDIRS += httpheader
SUBDIRS += jscontext
SUBDIRS += mailmessage
SUBDIRS += malloc
SUBDIRS += mpmsettings
SUBDIRS += multipartformdata
SUBDIRS += oauth2client
SUBDIRS += paginator
SUBDIRS += queue
SUBDIRS += rand
SUBDIRS += sharedmemory
SUBDIRS += sharedmemorykvs
SUBDIRS += sharedmemorymutex
SUBDIRS += smtpmailer
SUBDIRS += sqlitedb
SUBDIRS += sqlquery
SUBDIRS += stack
SUBDIRS += tcpsocket
SUBDIRS += url
SUBDIRS += urlrouter
SUBDIRS += urlrouter2
SUBDIRS += viewhelper
unix {
  SUBDIRS += redis memcached mongodb
}
linux-* {
  SUBDIRS += accessvalidator cors csrfprotection uringserver threadserver
}

fwtests.target = test
fwtests.commands = make check
QMAKE_EXTRA_TARGETS += fwtests
