/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tmailmessage.h"
#include <QDateTime>
#include <QRegularExpression>
#include <THttpUtility>
using namespace Tf;

namespace {

QByteArray plainTextType(QStringConverter::Encoding encoding)
{
    return QByteArray("text/plain; charset=\"") + QStringConverter::nameForEncoding(encoding) + '"';
}

// Returns the encoding if it has all the characters of the string; otherwise returns UTF-8
QStringConverter::Encoding encodingFor(const QString &str, QStringConverter::Encoding encoding)
{
    QStringEncoder encoder(encoding);
    const QByteArray encoded = encoder.encode(str);
    return (encoder.hasError()) ? QStringConverter::Utf8 : encoding;
}

}

/*!
  \class TMailMessage
  \brief The TMailMessage class represents one email message.

  \code
  TMailMessage mail;
  mail.setSubject("Hello");
  mail.setFrom("info@example.com", "Information");
  mail.addTo("foo@example.com", "Foo");
  mail.setBody("Hello,\nThis is a test.\n");

  TSmtpMailer mailer("smtp.example.com", 587);
  mailer.send(mail);
  \endcode

  The Date header is set to the current date and the content type to text/plain
  by the constructor. Attachments are not supported.
  \sa TActionMailer, TSmtpMailer, TSendmailMailer
*/

/*!
  Copy constructor.
*/
TMailMessage::TMailMessage(const TMailMessage &other) :
    TInternetMessageHeader(*static_cast<const TInternetMessageHeader *>(&other)),
    _mailBody(other._mailBody),
    _encoding(other._encoding),
    _recipientList(other._recipientList)
{
}


/*!
  Constructs an empty message, whose headers and body are encoded in the
  character set \a encoding. UTF-8 and ISO-8859-1 are supported; UTF-8 is used
  for the others, and also if the text has a character that ISO-8859-1 doesn't
  have.
*/
TMailMessage::TMailMessage(const QByteArray &encoding) :
    TInternetMessageHeader()
{
    init(encoding);
}


/*!
  This is an overloaded function.
*/
TMailMessage::TMailMessage(const char *encoding) :
    TInternetMessageHeader()
{
    init(encoding);
}


/*!
  Constructs a message by parsing the string \a str, which consists of the mail
  headers, an empty line and the body. The addresses of the To, Cc and Bcc
  headers are added to the recipients. If \a str contains no empty line, the
  whole of it is set to the body.
*/
TMailMessage::TMailMessage(const QString &str, const QByteArray &encoding) :
    TInternetMessageHeader()
{
    init(encoding);
    parse(str);
}


/*!
  Sets default values. Internal use only.
*/
void TMailMessage::init(const QByteArray &encoding)
{
    const auto enc = QStringConverter::encodingForName(encoding.constData());
    if (enc == QStringConverter::Latin1) {
        _encoding = QStringConverter::Latin1;
    } else {
        _encoding = QStringConverter::Utf8;
        if (enc != QStringConverter::Utf8 && !encoding.isEmpty()) {
            Tf::warn("Unsupported character set of mail: {}. UTF-8 is used.", encoding.constData());
        }
    }

    // Sets default values
    setCurrentDate();
    setContentType(plainTextType(_encoding));
}


inline int indexOfUsAscii(const QString &str, int from)
{
    for (int i = from; i < str.length(); ++i) {
        if (str[i].toLatin1() > 0)
            return i;
    }
    return -1;
}


/*!
  Parses the string \a str of the headers and the body.
*/
void TMailMessage::parse(const QString &str)
{
    static const QRegularExpression rx("(\\n\\n|\\r\\n\\r\\n)");

    auto match = rx.match(str);
    int idx = match.capturedStart();
    int bdidx = idx + match.capturedLength();

    if (idx < 0) {
        Tf::error("Not found mail headers");
        setBody(str);
    } else {
        QString header = str.left(idx);
        QByteArray ba;
        ba.reserve((int)(header.length() * 1.2));
        int i = 0;
        while (i < header.length()) {
            char c = header[i].toLatin1();
            if (c > 0) {
                ba += c;
                ++i;
            } else {  // not Latin-1 char
                int j = indexOfUsAscii(header, i);
                if (j < 0) {
                    j = header.length();
                }

                const QString text = header.mid(i, j - i);
                ba += THttpUtility::toMimeEncoded(text, encodingFor(text, _encoding));
                i = j;
            }
        }

        // Parses header
        TInternetMessageHeader::parse(ba);
        addRecipients(addresses("To"));
        addRecipients(addresses("Cc"));
        addRecipients(addresses("Bcc"));

        // Sets body
        QString body = str.mid(bdidx);
        setBody(body);
    }
}


/*!
  Returns the subject, decoded if it is MIME-encoded.
*/
QString TMailMessage::subject() const
{
    return THttpUtility::fromMimeEncoded(rawHeader("Subject"));
}


/*!
  Sets the subject to \a subject, which is MIME-encoded if necessary.
*/
void TMailMessage::setSubject(const QString &subject)
{
    setRawHeader("Subject", THttpUtility::toMimeEncoded(subject, encodingFor(subject, _encoding)));
}


/*!
  Adds the \a address with the display name \a friendlyName to the header
  \a field.
*/
void TMailMessage::addAddress(const QByteArray &field, const QByteArray &address, const QString &friendlyName)
{
    QByteArray addr = rawHeader(field);
    if (!addr.isEmpty()) {
        addr += ", ";
    }

    if (!friendlyName.isEmpty()) {
        QByteArray uname = friendlyName.toUtf8();
        if (uname.length() == friendlyName.length()) {
            addr += uname;
        } else {
            // multibyte char
            addr += THttpUtility::toMimeEncoded(friendlyName, encodingFor(friendlyName, _encoding));
        }
        addr += ' ';
    }

    addr += '<';
    addr += address.trimmed();
    addr += '>';
    setRawHeader(field, addr);
}


/*!
  Returns the value of the From header.
  \sa fromAddress()
*/
QByteArray TMailMessage::from() const
{
    return rawHeader("From");
}


/*!
  Returns only the mail address of the From header, without the display name.
*/
QByteArray TMailMessage::fromAddress() const
{
    QByteArrayList addr = addresses("From");
    return addr.value(0);
}


/*!
  Returns the mail addresses contained in the header \a field, without the
  display names.
*/
QByteArrayList TMailMessage::addresses(const QByteArray &field) const
{
    QByteArrayList addrList;
    const QByteArrayList lst = rawHeader(field).split(',');

    for (const auto &ba : lst) {
        QByteArray addr;
        int i = ba.indexOf('<');
        if (i >= 0) {
            int j = ba.indexOf('>', ++i);
            if (j > i) {
                addr = ba.mid(i, j - i);
            }
        } else {
            addr = ba.trimmed();
        }

        if (!addr.isEmpty() && !addrList.contains(addr))
            addrList << addr;
    }
    return addrList;
}


/*!
  Sets the From header to the \a address with the display name \a friendlyName.
*/
void TMailMessage::setFrom(const QByteArray &address, const QString &friendlyName)
{
    removeAllRawHeaders("From");
    addAddress("From", address, friendlyName);
}


/*!
  Returns the value of the To header.
*/
QByteArray TMailMessage::to() const
{
    return rawHeader("To");
}


/*!
  Adds the \a address with the display name \a friendlyName to the To header and
  to the recipients.
  \sa recipients()
*/
void TMailMessage::addTo(const QByteArray &address, const QString &friendlyName)
{
    addAddress("To", address, friendlyName);
    addRecipient(address);
}


/*!
  Returns the value of the Cc header.
*/
QByteArray TMailMessage::cc() const
{
    return rawHeader("Cc");
}


/*!
  Adds the \a address with the display name \a friendlyName to the Cc header and
  to the recipients.
*/
void TMailMessage::addCc(const QByteArray &address, const QString &friendlyName)
{
    addAddress("Cc", address, friendlyName);
    addRecipient(address);
}


/*!
  Returns the value of the Bcc header.
*/
QByteArray TMailMessage::bcc() const
{
    return rawHeader("Bcc");
}


/*!
  Adds the \a address with the display name \a friendlyName to the Bcc header and
  to the recipients.

  \note The Bcc header isn't contained in the message returned by
  toByteArray(), so that the addresses aren't disclosed to other recipients.
*/
void TMailMessage::addBcc(const QByteArray &address, const QString &friendlyName)
{
    addAddress("Bcc", address, friendlyName);
    addRecipient(address);
}


/*!
  Returns the body. Line breaks are LF.
*/
QString TMailMessage::body() const
{
    QByteArray ba = _mailBody;
    if (ba.contains(CRLF)) {
        ba.replace(CRLF, LF);
    }

    return QStringDecoder(_encoding).decode(ba);
}


/*!
  Sets the body to \a body. Line breaks of LF are converted to CRLF.
*/
void TMailMessage::setBody(const QString &body)
{
    const auto encoding = encodingFor(body, _encoding);
    if (encoding != _encoding) {
        if (contentType() == plainTextType(_encoding)) {
            setContentType(plainTextType(encoding));
        }
        _encoding = encoding;
    }

    QByteArray ba = QStringEncoder(_encoding).encode(body);
    _mailBody.resize(0);
    _mailBody.reserve(ba.length() + ba.count('\n'));

    for (int i = 0; i < ba.length(); ++i) {
        if (ba[i] == '\n' && i > 0 && ba[i - 1] != '\r') {
            _mailBody += CRLF;
        } else {
            _mailBody += ba[i];
        }
    }
}


/*!
  Returns the whole message to be sent, i.e.\ the headers and the body. The Bcc
  header is not contained.
  \sa recipients()
*/
QByteArray TMailMessage::toByteArray() const
{
    TInternetMessageHeader header(*this);
    header.removeAllRawHeaders("Bcc");  // Must not be disclosed to the recipients
    return header.toByteArray() + _mailBody;
}


/*!
  Adds the \a address to the recipients unless it is already contained.
*/
void TMailMessage::addRecipient(const QByteArray &address)
{
    // Duplication check
    for (const auto &recp : (const QByteArrayList &)_recipientList) {
        if (recp == address)
            return;
    }
    _recipientList << address;
}


/*!
  Adds the \a addresses to the recipients.
*/
void TMailMessage::addRecipients(const QByteArrayList &addresses)
{
    for (const auto &addr : (const QByteArrayList &)addresses) {
        addRecipient(addr);
    }
}


/*!
  Assignment operator.
*/
TMailMessage &TMailMessage::operator=(const TMailMessage &other)
{
    TInternetMessageHeader::operator=(*static_cast<const TInternetMessageHeader *>(&other));
    _mailBody = other._mailBody;
    _encoding = other._encoding;
    _recipientList = other._recipientList;
    return *this;
}

/*!
  \fn QByteArrayList TMailMessage::recipients() const
  Returns the mail addresses to which the message is sent, i.e.\ the ones of To,
  Cc and Bcc.
*/
