/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsmtpmailer.h"
#include "tsystemglobal.h"
#include <TPopMailer>
#include <QCoreApplication>
#include <QDateTime>
#include <QHostAddress>
#include <QSslSocket>
#include <QMessageAuthenticationCode>
using namespace Tf;

/*!
  \class TSmtpMailer
  \brief The TSmtpMailer class provides a simple functionality to send
  emails by SMTP.

  \code
  TSmtpMailer mailer("smtp.example.com", 587);
  mailer.setTlsRequired(true);
  mailer.setAuthenticationEnabled(true);
  mailer.setUserName("user");
  mailer.setPassword("password");
  if (!mailer.send(mail)) {
      tError() << "SMTP error: " << mailer.lastServerResponse();
  }
  \endcode

  The connection is encrypted by STARTTLS if the server supports it. SMTP over
  implicit TLS (SMTPS, port 465) is not supported.

  To send emails from a template, use TActionMailer.
  \sa TMailMessage, TActionMailer
*/

/*!
  Constructor. The host name and the port must be set before sending.
  \sa setHostName(), setPort()
*/
TSmtpMailer::TSmtpMailer(QObject *parent) :
    QObject(parent),
    _socket(new QSslSocket)
{
}


/*!
  Constructs a mailer for the SMTP server \a hostName with the \a port.
*/
TSmtpMailer::TSmtpMailer(const QString &hostName, uint16_t port, QObject *parent) :
    QObject(parent),
    _socket(new QSslSocket),
    _smtpHostName(hostName),
    _smtpPort(port)
{
}


/*!
  Destructor.
*/
TSmtpMailer::~TSmtpMailer()
{
    if (!_mailMessage.isEmpty()) {
        // tSystemWarn("Mail not sent. Deleted it.");
    }

    delete _pop;
    delete _socket;
}


/*!
  Moves this mailer to the thread \a targetThread, including its socket.
*/
void TSmtpMailer::moveToThread(QThread *targetThread)
{
    QObject::moveToThread(targetThread);
    _socket->moveToThread(targetThread);
    if (_pop) {
        _pop->moveToThread(targetThread);
    }
}


/*!
  Enables POP before SMTP if \a enable is true; otherwise disables it. Before
  sending, logs in to the POP server \a popServer with the \a port by the user
  name and the password of this mailer. APOP is used if \a apop is true.
*/
void TSmtpMailer::setPopBeforeSmtpAuthEnabled(const QString &popServer, uint16_t port, bool apop, bool enable)
{
    if (enable) {
        if (!_pop) {
            _pop = new TPopMailer();
        }

        _pop->setHostName(popServer);
        _pop->setPort(port);
        _pop->setApopEnabled(apop);

    } else {
        delete _pop;
        _pop = nullptr;
    }
}


/*!
  Returns the last response from the server, for error messages.
*/
QString TSmtpMailer::lastServerResponse() const
{
    return QString(_lastResponse);
}


/*!
  Sends the \a message and returns true if the server accepted it; otherwise
  returns false. This function blocks until it is completed. The message must
  have a From address and one or more recipients. Details of an error are output
  to the system log.
  \sa lastServerResponse(), sendLater()
*/
bool TSmtpMailer::send(const TMailMessage &message)
{
    _mailMessage = message;
    bool res = send();
    _mailMessage.clear();
    return res;
}


/*!
  Queues the \a message and returns immediately. It is sent by the event loop of
  the thread to which this mailer belongs, and then this mailer is deleted.
  Therefore the mailer must be created with \a new. The result can't be known
  except from the system log.

  \code
  auto *mailer = new TSmtpMailer("smtp.example.com", 587);
  mailer->moveToThread(Tf::app()->databaseContextMainThread());
  mailer->sendLater(mail);
  \endcode
*/
void TSmtpMailer::sendLater(const TMailMessage &message)
{
    _mailMessage = message;
    QMetaObject::invokeMethod(this, "sendAndDeleteLater", Qt::QueuedConnection);
}


/*!
  Sends the queued message and deletes this object. Internal use only.
*/
void TSmtpMailer::sendAndDeleteLater()
{
    send();
    _mailMessage.clear();
    deleteLater();
}


/*!
  Sends the message that has been set. Internal use only.
*/
bool TSmtpMailer::send()
{
    QMutexLocker locker(&_sendMutex);  // Lock for load reduction of mail server

    if (_pop) {
        // POP before SMTP
        _pop->setUserName(_username);
        _pop->setPassword(_password);
        _pop->connectToHost();
        _pop->quit();

        Tf::msleep(100);  // sleep
    }

    if (_smtpHostName.isEmpty() || _smtpPort <= 0) {
        tSystemError("SMTP: Bad Argument: hostname:{} port:{}", _smtpHostName, _smtpPort);
        return false;
    }

    if (_mailMessage.fromAddress().trimmed().isEmpty()) {
        tSystemError("SMTP: Bad Argument: From-address empty");
        return false;
    }

    if (_mailMessage.recipients().isEmpty()) {
        tSystemError("SMTP: Bad Argument: Recipients empty");
        return false;
    }

    if (!connectToHost(_smtpHostName, _smtpPort)) {
        tSystemError("SMTP: Connect Error: hostname:{} port:{}", _smtpHostName, _smtpPort);
        return false;
    }

    if (_mailMessage.date().isEmpty()) {
        _mailMessage.setCurrentDate();
    }

    if (!cmdEhlo()) {
        if (!cmdHelo()) {
            tSystemError("SMTP: HELO/EHLO Command Failed");
            cmdQuit();
            return false;
        }
    }

    if (_tlsRequire && !_tlsAvailable) {
        tSystemError("SMTP: STARTTLS not supported");
        cmdQuit();
        return false;
    }

    if (_tlsAvailable) {
        if (!cmdStartTls()) {
            cmdQuit();
            return false;
        }
    }

    if (_authEnable) {
        if (!cmdAuth()) {
            tSystemError("SMTP: User Authentication Failed: username:{} : [{}]", (const char *)_username.data(), lastServerResponse());
            cmdQuit();
            return false;
        }
    }

    if (!cmdRset()) {
        tSystemError("SMTP: RSET Command Failed: [{}]", lastServerResponse());
        cmdQuit();
        return false;
    }

    if (!cmdMail(_mailMessage.fromAddress())) {
        tSystemError("SMTP: MAIL Command Failed: [{}]", lastServerResponse());
        cmdQuit();
        return false;
    }

    if (!cmdRcpt(_mailMessage.recipients())) {
        tSystemError("SMTP: RCPT Command Failed: [{}]", lastServerResponse());
        cmdQuit();
        return false;
    }

    if (!cmdData(_mailMessage.toByteArray())) {
        tSystemError("SMTP: DATA Command Failed: [{}]", lastServerResponse());
        cmdQuit();
        return false;
    }

    cmdQuit();
    return true;
}


/*!
  Returns the response of CRAM-MD5 authentication to the challenge \a in.
  Internal use only.
*/
QByteArray TSmtpMailer::authCramMd5(const QByteArray &in, const QByteArray &username, const QByteArray &password)
{
    QByteArray out = username;
    out += " ";
    out += QMessageAuthenticationCode::hash(QByteArray::fromBase64(in), password, QCryptographicHash::Md5).toHex();
    return out.toBase64();
}


bool TSmtpMailer::connectToHost(const QString &hostName, uint16_t port)
{
    _socket->connectToHost(hostName, port);
    if (!_socket->waitForConnected(5000)) {
        tSystemError("SMTP server connect error: {}", _socket->errorString());
        return false;
    }
    return (read() == 220);
}


bool TSmtpMailer::cmdEhlo()
{
    QByteArray ehlo;
    ehlo.append("EHLO [");
    ehlo.append(qUtf8Printable(_socket->localAddress().toString()));
    ehlo.append("]");

    QByteArrayList reply;
    if (cmd(ehlo, &reply) != 250) {
        return false;
    }

    // Gets AUTH methods
    for (auto &s : (const QByteArrayList &)reply) {
        QString str(s);
        if (str.startsWith("AUTH ", Qt::CaseInsensitive)) {
            _svrAuthMethods = str.mid(5).split(' ', Tf::SkipEmptyParts);
            tSystemDebug("AUTH: {}", _svrAuthMethods.join(","));
        }
        if (str.startsWith("STARTTLS", Qt::CaseInsensitive)) {
            _tlsAvailable = true;
        }
    }
    return true;
}


bool TSmtpMailer::cmdHelo()
{
    QByteArray helo;
    helo.append("HELO [");
    helo.append(qUtf8Printable(_socket->localAddress().toString()));
    helo.append("]");

    QByteArrayList reply;
    if (cmd(helo, &reply) != 250) {
        return false;
    }

    _tlsAvailable = false;
    _authEnable = false;
    return true;
}


bool TSmtpMailer::cmdStartTls()
{
    int code = cmd("STARTTLS");
    if (code != 220) {
        tSystemError("SMTP: STARTTLS failed [reply:{}]", code);
        return false;
    }

    _socket->startClientEncryption();
    if (!_socket->waitForEncrypted(5000)) {
        tSystemError("SMTP STARTTLS negotiation timeout: {}", _socket->errorString());
        auto errors = _socket->sslHandshakeErrors();

        for (const auto &err : errors) {
            tSystemError("SMTP SSL error : {} [{}]", err.errorString(), (int)err.error());
        }
        return false;
    }

    if (!cmdEhlo()) {
        tSystemError("SMTP: EHLO Command Failed");
        cmdQuit();
        return false;
    }
    return true;
}


bool TSmtpMailer::cmdAuth()
{
    if (_svrAuthMethods.isEmpty())
        return true;

    if (_username.isEmpty() || _password.isEmpty()) {
        tSystemError("SMTP: AUTH Bad Argument: No username or password");
        return false;
    }

    QByteArrayList reply;
    QByteArray auth;
    bool res = false;

    // Try CRAM-MD5
    if (_svrAuthMethods.contains("CRAM-MD5", Qt::CaseInsensitive)) {
        auth = "AUTH CRAM-MD5";
        if (cmd(auth, &reply) == 334 && !reply.isEmpty()) {
            QByteArray md5 = authCramMd5(reply.first(), _username, _password);
            res = (cmd(md5) == 235);
        }
    }

    // Try LOGIN
    if (!res && _svrAuthMethods.contains("LOGIN", Qt::CaseInsensitive)) {
        auth = "AUTH LOGIN";
        if (cmd(auth) == 334 && cmd(_username.toBase64()) == 334 && cmd(_password.toBase64()) == 235) {
            res = true;
        }
    }

    // Try PLAIN
    if (!res && _svrAuthMethods.contains("PLAIN", Qt::CaseInsensitive)) {
        auth = "AUTH PLAIN ";
        auth += QByteArray().append(_username).append('\0').append(_username).append('\0').append(_password).toBase64();
        res = (cmd(auth) == 235);
    }

    return res;
}


bool TSmtpMailer::cmdRset()
{
    QByteArray rset("RSET");
    return (cmd(rset) == 250);
}


bool TSmtpMailer::cmdMail(const QByteArray &from)
{
    if (from.isEmpty())
        return false;

    QByteArray mail("MAIL FROM:<" + from + '>');
    return (cmd(mail) == 250);
}


bool TSmtpMailer::cmdRcpt(const QByteArrayList &to)
{
    if (to.isEmpty())
        return false;

    for (auto &tostr : to) {
        QByteArray rcpt("RCPT TO:<" + tostr + '>');
        if (cmd(rcpt) != 250) {
            return false;
        }
    }
    return true;
}


bool TSmtpMailer::cmdData(const QByteArray &message)
{
    QByteArray data("DATA");
    if (cmd(data) != 354) {
        return false;
    }

    QByteArray lines;
    lines.reserve(message.length() + message.length() / 32);

    // Doubles the dot at the beginning of a line (RFC 5321, 4.5.2). Otherwise, a line of only a dot ends the message,
    // and the rest of it is executed as commands. A bare CR or LF, which some servers regard as a line break, is
    // converted to CRLF.
    bool lineHead = true;
    for (int i = 0; i < message.length(); ++i) {
        const char c = message[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < message.length() && message[i + 1] == '\n') {
                ++i;
            }
            lines += CRLF;
            lineHead = true;
            continue;
        }

        if (c == '.' && lineHead) {
            lines += '.';
        }
        lines += c;
        lineHead = false;
    }
    return (cmd(lines + CRLF + '.' + CRLF) == 250);
}


bool TSmtpMailer::cmdQuit()
{
    QByteArray quit("QUIT");
    return (cmd(quit) == 221);
}


int TSmtpMailer::cmd(const QByteArray &command, QByteArrayList *reply)
{
    _lastResponse.resize(0);
    if (!write(command))
        return -1;

    return read(reply);
}


bool TSmtpMailer::write(const QByteArray &command)
{
    QByteArray cmd = command;
    if (!cmd.endsWith(CRLF)) {
        cmd += CRLF;
    }

    int len = _socket->write(cmd);
    _socket->flush();
    tSystemDebug("C: {}", (const char*)cmd.trimmed().data());
    return (len == cmd.length());
}


int TSmtpMailer::read(QByteArrayList *reply)
{
    if (reply) {
        reply->clear();
    }

    int code = 0;
    QByteArray rcv;
    for (;;) {
        rcv = _socket->readLine().trimmed();
        if (rcv.isEmpty()) {
            if (_socket->waitForReadyRead(5000)) {
                continue;
            } else {
                break;
            }
        }
        tSystemDebug("S: {}", (const char*)rcv.data());

        if (code == 0)
            code = rcv.left(3).toInt();

        if (rcv.length() < 4)
            break;

        if (reply) {
            QByteArray ba = rcv.mid(4);
            if (!ba.isEmpty())
                *reply << ba;
        }

        if (code > 0 && rcv.at(3) == ' ')
            break;
    }
    _lastResponse = rcv;
    return code;
}


/*  Reply Codes

      211 System status, or system help reply
      214 Help message
          (Information on how to use the receiver or the meaning of a
          particular non-standard command; this reply is useful only
          to the human user)
      220 <domain> Service ready
      221 <domain> Service closing transmission channel
      235 Authentication successful
      250 Requested mail action okay, completed
      251 User not local; will forward to <forward-path>
      252 Cannot VRFY user, but will accept message and attempt
          delivery
      334 Continuation
      354 Start mail input; end with <CRLF>.<CRLF>
      421 <domain> Service not available, closing transmission channel
          (This may be a reply to any command if the service knows it
          must shut down)
      450 Requested mail action not taken: mailbox unavailable
          (e.g., mailbox busy)
      451 Requested action aborted: local error in processing
      452 Requested action not taken: insufficient system storage
      454 TLS not available due to temporary reason
      500 Syntax error, command unrecognized
          (This may include errors such as command line too long)
      501 Syntax error in parameters or arguments
      502 Command not implemented (see section 4.2.4)
      503 Bad sequence of commands
      504 Command parameter not implemented
      550 Requested action not taken: mailbox unavailable
          (e.g., mailbox not found, no access, or command rejected
          for policy reasons)
      551 User not local; please try <forward-path>
          (See section 3.4)
      552 Requested mail action aborted: exceeded storage allocation
      553 Requested action not taken: mailbox name not allowed
          (e.g., mailbox syntax incorrect)
      554 Transaction failed  (Or, in the case of a connection-opening
          response, "No SMTP service here")
*/

/*!
  \fn QString TSmtpMailer::key() const
  Returns "smtp".
*/

/*!
  \fn QString TSmtpMailer::hostName() const
  Returns the host name of the SMTP server.
*/

/*!
  \fn void TSmtpMailer::setHostName(const QString &hostName)
  Sets the host name of the SMTP server to \a hostName.
*/

/*!
  \fn uint16_t TSmtpMailer::port() const
  Returns the port number of the SMTP server.
*/

/*!
  \fn void TSmtpMailer::setPort(uint16_t port)
  Sets the port number of the SMTP server to \a port.
*/

/*!
  \fn void TSmtpMailer::setAuthenticationEnabled(bool enable)
  Enables SMTP authentication if \a enable is true; otherwise disables it.
  CRAM-MD5, LOGIN and PLAIN are supported. Default is false.
  \sa setUserName(), setPassword()
*/

/*!
  \fn void TSmtpMailer::setTlsRequired(bool require)
  If \a require is true, sending fails when the server doesn't support STARTTLS.
  If false, which is the default, the message is sent without encryption to such
  a server.
*/

/*!
  \fn void TSmtpMailer::setUserName(const QByteArray &username)
  Sets the user name for authentication to \a username.
*/

/*!
  \fn void TSmtpMailer::setPassword(const QByteArray &password)
  Sets the password for authentication to \a password.
*/
