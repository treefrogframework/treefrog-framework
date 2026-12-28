/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "taccesslogstream.h"
#include "tfilelogger.h"

/*!
  \class TAccessLogStream
  \brief The TAccessLogStream class provides a stream for access log.
*/


TAccessLogStream::TAccessLogStream(const QString &fileName)
{
    TFileLogger *fileLogger = new TFileLogger;
    fileLogger->setFileName(fileName);
    fileLogger->open();
    _logger = fileLogger;
}


TAccessLogStream::~TAccessLogStream()
{
    _logger->flush();
    delete _logger;
}


void TAccessLogStream::writeLog(const QByteArray &log)
{
    if (_logger->isOpen()) {
        _logger->log(log);
    }
}


void TAccessLogStream::flush()
{
    _logger->flush();
}
