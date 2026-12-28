/* Copyright (c) 2013-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tpopmailer.h"
#include "tsystemglobal.h"
#include <QCryptographicHash>
#include <QTcpSocket>
using namespace Tf;

/*!
  \class TPopMailer
  \brief The TPopMailer class provides a simple functionality to receive
  emails by POP3. TLS is not supported.

  \code
  TPopMailer pop("pop.example.com", 110);
  pop.setUserName("user");
  pop.setPassword("password");
  if (pop.connectToHost()) {
      QByteArray message = pop.readMail(1);
      pop.quit();
  }
  \endcode
  \sa TSmtpMailer
*/

/*!
  Constructor. The host name and the port must be set before connecting.
*/
TPopMailer::TPopMailer(QObject *parent) :
    QObject(parent),
    _socket(new QTcpSocket)
{
}


/*!
  Constructs a mailer for the POP server \a hostName with the \a port.
*/
TPopMailer::TPopMailer(const QString &hostName, uint16_t port, QObject *parent) :
    QObject(parent),
    _socket(new QTcpSocket),
    _popHostName(hostName),
    _popPort(port)
{
}


/*!
  Destructor.
*/
TPopMailer::~TPopMailer()
{
    delete _socket;
}


/*!
  Sets the host name of the POP server to \a hostName.
*/
void TPopMailer::setHostName(const QString &hostName)
{
    _popHostName = hostName;
}


/*!
  Sets the port number of the POP server to \a port.
*/
void TPopMailer::setPort(uint16_t port)
{
    _popPort = port;
}


/*!
  Uses APOP for authentication if \a enable is true; otherwise uses USER and PASS
  commands, which send the password as plain text. Default is false.
*/
void TPopMailer::setApopEnabled(bool enable)
{
    _apopEnabled = enable;
}


/*!
  Connects to the POP server and logs in to it. Returns true if successful;
  otherwise returns false.
*/
bool TPopMailer::connectToHost()
{
    bool ret = false;

    if (_popHostName.isEmpty() || _popPort <= 0) {
        tSystemError("POP: Bad Argument: hostname:{} port:{}", _popHostName, _popPort);
        return ret;
    }

    _socket->connectToHost(_popHostName, _popPort);
    if (!_socket->waitForConnected(5000)) {
        tSystemError("POP server connect error: {}", _socket->errorString());
        return ret;
    }
    tSystemDebug("POP server connected: {}:{}", _popHostName, _popPort);

    QByteArray response;
    readResponse(&response);

    QByteArray apopToken;
    int i = response.indexOf('<');
    int j = response.indexOf('>');
    if (i >= 0 && j > i) {
        apopToken = response.mid(i, j - i + 1);
        tSystemDebug("APOP token: {}", (const char*)apopToken.data());
    }

    if (_apopEnabled) {
        // APOP authentication
        ret = cmdApop(apopToken);
    } else {
        // POP authentication
        ret = (cmdUser() && cmdPass());
    }

    if (!ret) {
        tSystemWarn("POP authorization failed");
    }

    return ret;
}


/*!
  Returns the whole message of the number \a index, including its headers. The
  number of the first message is 1. If an error occurs, returns an empty byte
  array. The message isn't deleted from the server.
*/
QByteArray TPopMailer::readMail(int index)
{
    QByteArray msg;
    cmdRetr(index, msg);
    return msg;
}


/*!
  Logs out from the server and closes the connection.
*/
void TPopMailer::quit()
{
    cmdQuit();
}


bool TPopMailer::cmdUser()
{
    QByteArray user("USER ");
    user += _userName;
    return cmd(user);
}


bool TPopMailer::cmdPass()
{
    QByteArray pass("PASS ");
    pass += _password;
    return cmd(pass);
}


bool TPopMailer::cmdApop(const QByteArray &token)
{
    QByteArray apop("APOP ");
    apop += _userName;
    apop += ' ';
    QByteArray data = token + _password;
    apop += QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex();
    return cmd(apop);
}


bool TPopMailer::cmdStat()
{
    QByteArray stat("STAT");
    return cmd(stat);
}


bool TPopMailer::cmdRetr(int index, QByteArray &message)
{
    QByteArray retr("RETR ");
    retr += QByteArray::number(index);
    message.resize(0);
    const QByteArray eol = QByteArrayLiteral(".") + CRLF;

    bool res = cmd(retr);
    if (res) {
        while (_socket->waitForReadyRead(5000)) {
            message += _socket->readAll();
            if (message.endsWith(eol)) {
                break;
            }
        }
    }
    return res;
}


bool TPopMailer::cmdQuit()
{
    QByteArray quit("QUIT");
    return cmd(quit);
}


bool TPopMailer::cmd(const QByteArray &command, QByteArray *reply)
{
    if (!write(command))
        return false;

    return readResponse(reply);
}


bool TPopMailer::write(const QByteArray &command)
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


bool TPopMailer::readResponse(QByteArray *reply)
{
    bool ret = false;

    if (reply) {
        reply->resize(0);
    }

    if (_socket->waitForReadyRead(5000)) {
        QByteArray rcv = _socket->readLine();
        tSystemDebug("S: {}", (const char*)rcv.data());

        if (rcv.startsWith("+OK")) {
            ret = true;
            if (reply) {
                *reply = rcv.mid(3).trimmed();
            }
        } else if (rcv.startsWith("-ERR")) {
            if (reply) {
                *reply = rcv.mid(4).trimmed();
            }
        } else {
            tSystemError("S: {}", (const char *)rcv.data());
        }
    }
    return ret;
}

/*!
  \fn QString TPopMailer::key() const
  Returns "pop".
*/

/*!
  \fn QString TPopMailer::hostName() const
  Returns the host name of the POP server.
*/

/*!
  \fn uint16_t TPopMailer::port() const
  Returns the port number of the POP server.
*/

/*!
  \fn void TPopMailer::setUserName(const QByteArray &username)
  Sets the user name for authentication to \a username.
*/

/*!
  \fn void TPopMailer::setPassword(const QByteArray &password)
  Sets the password for authentication to \a password.
*/
