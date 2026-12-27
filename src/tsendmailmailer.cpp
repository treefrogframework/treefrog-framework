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
*/
TSendmailMailer::TSendmailMailer(const QString &command, QObject *parent) :
    QObject(parent),
    sendmailCmd(command),
    mailMessage()
{
}


/*!
  Destructor.
*/
TSendmailMailer::~TSendmailMailer()
{
    if (!mailMessage.isEmpty()) {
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
    mailMessage = message;
    bool res = send();
    mailMessage.clear();
    return res;
}


/*!
  Queues the \a message and returns immediately. It is sent by the event loop of
  the thread to which this mailer belongs, and then this mailer is deleted.
  Therefore the mailer must be created with \a new.
*/
void TSendmailMailer::sendLater(const TMailMessage &message)
{
    mailMessage = message;
    QMetaObject::invokeMethod(this, "sendAndDeleteLater", Qt::QueuedConnection);
}


/*!
  Sends the queued message and deletes this object. Internal use only.
*/
void TSendmailMailer::sendAndDeleteLater()
{
    send();
    mailMessage.clear();
    deleteLater();
}


/*!
  Sends the message that has been set. Internal use only.
*/
bool TSendmailMailer::send()
{
    QMutexLocker locker(&sendMutex);  // Global lock for load reduction of mail server
    if (sendmailCmd.isEmpty()) {
        return false;
    }

    QStringList args;
    QByteArray rawmail = mailMessage.toByteArray();
    const QByteArrayList recipients = mailMessage.recipients();

    for (auto &recipt : recipients) {
        args.clear();
        args << recipt;

        QProcess sendmail;
        sendmail.start(sendmailCmd, args);
        if (!sendmail.waitForStarted(5000)) {
            tSystemError("Sendmail error. CMD: {}", sendmailCmd);
            return false;
        }

        sendmail.write(rawmail);
        sendmail.write("\n.\n");
        sendmail.waitForFinished();
        tSystemDebug("Mail sent. Recipients: {}", recipt.data());
    }

    return true;
}

/*!
  \fn QString TSendmailMailer::key() const
  Returns "sendmail".
*/
