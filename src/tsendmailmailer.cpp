/* Copyright (c) 2014-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsendmailmailer.h"
#include "tsystemglobal.h"
#include <QMutex>
#include <TWebApplication>

namespace {
QMutex sendMutex;
}

/*!
  \class TSendmailMailer
  \brief The TSendmailMailer class provides a simple functionality to send
  emails by sendmail command.
  \sa TActionMailer, TSmtpMailer
*/

/*!
  Constructs a mailer that uses the \a command, such as "/usr/sbin/sendmail".
  The command is executed with the option -i and the address of the recipient,
  and must read the message from the standard input until the end of it.
*/
TSendmailMailer::TSendmailMailer(const QString &command, QObject *parent) :
    QObject(parent),
    _sendmailCmd(command),
    _mailMessage()
{
}


/*!
  Destructor.
*/
TSendmailMailer::~TSendmailMailer()
{
    if (!_mailMessage.isEmpty()) {
        tSystemWarn("Mail not sent. Deleted it.");
    }
}


/*!
  Sends the \a message by the command and returns true if the command was started
  for each of the recipients; otherwise returns false. The exit status of the
  command isn't checked. This function blocks until it is completed.
*/
bool TSendmailMailer::send(const TMailMessage &message)
{
    _mailMessage = message;
    bool res = send();
    _mailMessage.clear();
    return res;
}


/*!
  Queues the \a message and returns immediately. It is sent by the event loop of
  the thread to which this mailer belongs, and then this mailer is deleted.
  Therefore the mailer must be created with \a new.
*/
void TSendmailMailer::sendLater(const TMailMessage &message)
{
    _mailMessage = message;
    QMetaObject::invokeMethod(this, "sendAndDeleteLater", Qt::QueuedConnection);
}


/*!
  Sends the queued message and deletes this object. Internal use only.
*/
void TSendmailMailer::sendAndDeleteLater()
{
    send();
    _mailMessage.clear();
    deleteLater();
}


/*!
  Sends the message that has been set. Internal use only.
*/
bool TSendmailMailer::send()
{
    QMutexLocker locker(&sendMutex);  // Global lock for load reduction of mail server
    if (_sendmailCmd.isEmpty()) {
        return false;
    }

    QStringList args;
    QByteArray rawmail = _mailMessage.toByteArray();
    const QByteArrayList recipients = _mailMessage.recipients();

    for (auto &recipt : recipients) {
        args.clear();
        args << "-i" << recipt;  // -i: doesn't regard a line of only a dot as the end of the message

        QProcess sendmail;
        sendmail.start(_sendmailCmd, args);
        if (!sendmail.waitForStarted(5000)) {
            tSystemError("Sendmail error. CMD: {}", _sendmailCmd);
            return false;
        }

        sendmail.write(rawmail);
        sendmail.write("\n");
        sendmail.closeWriteChannel();
        sendmail.waitForFinished();
        tSystemDebug("Mail sent. Recipients: {}", recipt.data());
    }

    return true;
}

/*!
  \fn QString TSendmailMailer::key() const
  Returns "sendmail".
*/
