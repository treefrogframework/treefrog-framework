#pragma once
//
// WebSocket client for the tests of the servers
//
#include "../common/client.h"
#include <QtEndian>


class WebSocketClient : public Client {
public:
    enum OpCode {
        Continuation = 0x0,
        Text = 0x1,
        Binary = 0x2,
        Close = 0x8,
        Ping = 0x9,
        Pong = 0xA,
        Disconnected = -1,
    };

    struct Message {
        int opCode {Disconnected};
        QByteArray payload;

        // Close code
        int code() const { return payload.size() < 2 ? 0 : qFromBigEndian<quint16>(payload.constData()); }
    };

    using Client::Client;

    static QByteArray handshake(const QByteArray &path, const QByteArray &header = QByteArray())
    {
        // The example of RFC 6455
        return "GET " + path + " HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" + header + "\r\n";
    }

    bool open(const QByteArray &path, const QByteArray &header = QByteArray())
    {
        send(handshake(path, header));
        return receive().status == 101;
    }

    static QByteArray frame(int opCode, const QByteArray &payload, bool fin = true)
    {
        const char mask[4] = {0x12, 0x34, 0x56, 0x78};
        QByteArray data;
        data += (char)(opCode | (fin ? 0x80 : 0));
        if (payload.size() < 126) {
            data += (char)(0x80 | payload.size());
        } else if (payload.size() < 65536) {
            data += (char)(0x80 | 126);
            const quint16 len = qToBigEndian((quint16)payload.size());
            data.append((const char *)&len, sizeof(len));
        } else {
            data += (char)(0x80 | 127);
            const quint64 len = qToBigEndian((quint64)payload.size());
            data.append((const char *)&len, sizeof(len));
        }
        data.append(mask, 4);
        const qsizetype pos = data.size();
        data += payload;
        for (qsizetype i = 0; i < payload.size(); i++) {
            data[pos + i] = data[pos + i] ^ mask[i % 4];
        }
        return data;
    }

    static QByteArray closePayload(int code)
    {
        const quint16 c = qToBigEndian((quint16)code);
        return QByteArray((const char *)&c, sizeof(c));
    }

    void sendFrame(int opCode, const QByteArray &payload, bool fin = true) { send(frame(opCode, payload, fin)); }

    Message receiveMessage()
    {
        Message message;
        if (!fill(2)) {
            return message;
        }
        qint64 len = (quint8)_buf[1];  // Not masked
        int pos = 2;
        if (len == 126) {
            pos = 4;
            if (!fill(pos)) {
                return message;
            }
            len = qFromBigEndian<quint16>(_buf.constData() + 2);
        } else if (len == 127) {
            pos = 10;
            if (!fill(pos)) {
                return message;
            }
            len = qFromBigEndian<quint64>(_buf.constData() + 2);
        }
        if (len < 0 || !fill(pos + len)) {
            return message;
        }
        message.opCode = _buf[0] & 0x0F;
        message.payload = _buf.mid(pos, len);
        _buf.remove(0, pos + len);
        return message;
    }

    QByteArray echo(const QByteArray &text)
    {
        sendFrame(Text, text);
        return receiveMessage().payload;
    }

private:
    bool fill(qint64 size)
    {
        while (_buf.size() < size) {
            if (recv() <= 0) {
                return false;
            }
        }
        return true;
    }
};
