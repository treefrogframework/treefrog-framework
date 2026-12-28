include(../test.pri)
TARGET = tcpsocket
SOURCES = tcpsocket.cpp
windows:LIBS += -lws2_32
