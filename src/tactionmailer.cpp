/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QProcess>
#include <TActionMailer>
#include <TActionView>
#include <TAppSettings>
#include <TDispatcher>
#include <TMailMessage>
#include <TSendmailMailer>
#include <TSmtpMailer>
#include <TWebApplication>

constexpr auto CONTROLLER_NAME = "mailer";
constexpr auto ACTIONE_NAME = "mail";

/*!
  \class TActionMailer
  \brief The TActionMailer class is the base class of mailers, which create an
  email from a template and send it.

  A mailer and the template views/mailer/mail.erb are created by the command
  "tspawn mailer <name> <action>...". The template consists of the mail headers,
  an empty line and the body:

  \verbatim
  Subject: <%==$ subject %>
  From: <%==$ from %>
  To: <%==$ to %>

  Hello <%==$ userName %>,
  ...
  \endverbatim

  The variables used in the template are exported by texport() in the mailer:

  \code
  void InfoMailer::send(const QString &to, const QString &userName)
  {
      QString subject = "Welcome";
      QString from = "info@example.com";
      texport(subject);
      texport(from);
      texport(to);
      texport(userName);
      deliver("mail");
  }

  // In an action of a controller
  InfoMailer().send(address, name);
  \endcode

  How to send emails is set by the settings \a ActionMailer.* in the
  application.ini, such as \a ActionMailer.DeliveryMethod,
  \a ActionMailer.smtp.HostName and \a ActionMailer.smtp.Port.
  \sa TSmtpMailer, TSendmailMailer, TMailMessage
*/

/*!
  Constructor.
*/
TActionMailer::TActionMailer() :
    TAbstractController()
{
}

/*!
  Returns the controller name, "mailer".
*/
QString TActionMailer::name() const
{
    return CONTROLLER_NAME;
}

/*!
  Returns the active action name, "mail".
*/
QString TActionMailer::activeAction() const
{
    return ACTIONE_NAME;
}

/*!
  Creates an email by setting the exported variables to the template
  views/mailer/\a templateName.erb, and delivers it according to the setting
  \a ActionMailer.DeliveryMethod in the application.ini:

  \li smtp : sends it to the SMTP server.
  \li sendmail : sends it by the command of
             \a ActionMailer.sendmail.CommandLocation.
  \li (empty) : doesn't send it. Returns true.

  If the setting \a ActionMailer.DelayedDelivery is true, this function only
  queues the email, which is sent in another thread; otherwise it blocks until
  the email is sent.

  Returns false if the template doesn't exist, if the created message is empty
  or if the setting of the delivery method is invalid. A failure of sending
  isn't returned but is output to the system log, so true doesn't mean that the
  email was sent. To know the result, use TSmtpMailer::send() directly.
*/
bool TActionMailer::deliver(const QString &templateName)
{
    // Creates the view-object
    TDispatcher<TActionView> viewDispatcher(viewClassName(CONTROLLER_NAME, templateName));
    TActionView *view = viewDispatcher.object();
    if (!view) {
        tSystemError("no such template : {}", templateName);
        return false;
    }

    view->setVariantMap(allVariants());
    QString msg = view->toString();
    if (msg.isEmpty()) {
        tSystemError("Mail Message Empty: template name:{}", templateName);
        return false;
    }

    TMailMessage mail(msg, Tf::appSettings()->value(Tf::ActionMailerCharacterSet).toByteArray());

    // Sets SMTP settings
    bool delay = Tf::appSettings()->value(Tf::ActionMailerDelayedDelivery).toBool();

    QByteArray dm = Tf::appSettings()->value(Tf::ActionMailerDeliveryMethod).toByteArray().toLower();
    if (dm == "smtp") {
        // SMTP
        TSmtpMailer *mailer = new TSmtpMailer();
        mailer->setHostName(Tf::appSettings()->value(Tf::ActionMailerSmtpHostName).toByteArray());
        mailer->setPort(Tf::appSettings()->value(Tf::ActionMailerSmtpPort).toUInt());
        mailer->setTlsRequired(Tf::appSettings()->value(Tf::ActionMailerSmtpRequireTLS).toBool());
        mailer->setAuthenticationEnabled(Tf::appSettings()->value(Tf::ActionMailerSmtpAuthentication).toBool());
        mailer->setUserName(Tf::appSettings()->value(Tf::ActionMailerSmtpUserName).toByteArray());
        mailer->setPassword(Tf::appSettings()->value(Tf::ActionMailerSmtpPassword).toByteArray());
        tSystemDebug("{}", mail.toByteArray());

        // POP before SMTP
        if (Tf::appSettings()->value(Tf::ActionMailerSmtpEnablePopBeforeSmtp).toBool()) {
            QByteArray popSvr = Tf::appSettings()->value(Tf::ActionMailerSmtpPopServerHostName).toByteArray();
            uint16_t popPort = Tf::appSettings()->value(Tf::ActionMailerSmtpPopServerPort).toInt();
            bool apop = Tf::appSettings()->value(Tf::ActionMailerSmtpPopServerEnableApop).toBool();

            mailer->setPopBeforeSmtpAuthEnabled(popSvr, popPort, apop, true);
        }

        // Sends email
        if (delay) {
            mailer->moveToThread(Tf::app()->databaseContextMainThread());
            mailer->sendLater(mail);
        } else {
            mailer->send(mail);
            mailer->deleteLater();
        }

    } else if (dm == "sendmail") {
        // Command location of 'sendmail'
        QString cmd = Tf::appSettings()->value(Tf::ActionMailerSendmailCommandLocation).toString().trimmed();
        if (cmd.isEmpty()) {
            cmd = Tf::appSettings()->value(Tf::ActionMailerSendmailCommandLocation).toString().trimmed();
        }

        if (!cmd.isEmpty()) {
            TSendmailMailer *mailer = new TSendmailMailer(cmd);
            QByteArray rawmail = mail.toByteArray();
            QByteArrayList recipients = mail.recipients();

            if (delay) {
                mailer->moveToThread(Tf::app()->databaseContextMainThread());
                mailer->sendLater(mail);
            } else {
                mailer->send(mail);
                mailer->deleteLater();
            }
        }

    } else if (dm.isEmpty()) {
        // not send
    } else {
        // Bad parameter
        tSystemError("SMTP: Bad Parameter: ActionMailer.DeliveryMethod: {}", (const char *)dm.data());
        return false;
    }
    return true;
}
