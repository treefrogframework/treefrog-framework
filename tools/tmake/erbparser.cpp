/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "erbparser.h"
#include "erbconverter.h"
#include <THtmlParser>


static QString semicolonTrim(const QString &str)
{
    QString res = str;
    for (;;) {
        res = res.trimmed();
        if (!res.endsWith(';'))
            break;

        res.chop(1);
    }
    return res;
}


static bool isAsciiString(const QString &str)
{
    for (auto &c : str) {
        if (c.unicode() >= 128)
            return false;
    }
    return true;
}


void ErbParser::parse(const QString &erb)
{
    _srcCode.clear();
    _srcCode.reserve(erb.length() * 2);

    // trimming strongly
    if (_trimMode == StrongTrim) {
        _erbData.clear();
        for (auto &line : (const QStringList &)erb.split('\n', Tf::SkipEmptyParts)) {
            QString trm = THtmlParser::trim(line);
            if (!trm.isEmpty()) {
                _erbData += trm;
                _erbData += '\n';
            }
        }
        _erbData = THtmlParser::trim(_erbData);
    } else {
        _erbData = erb;
    }
    _pos = 0;

    while (_pos < _erbData.length()) {
        int i = _erbData.indexOf("<%", _pos);
        QString text = _erbData.mid(_pos, i - _pos);
        if (!text.isEmpty()) {
            // HTML output
            if (isAsciiString(text)) {
                _srcCode += QLatin1String("  responsebody += QStringLiteral(\"");
            } else {
                _srcCode += QLatin1String("  responsebody += tr(\"");
            }
            _srcCode += ErbConverter::escapeNewline(text);
            _srcCode += QLatin1String("\");\n");
        }

        if (i >= 0) {
            _pos = i;
            parsePercentTag();
        } else {
            break;
        }
    }
}


bool ErbParser::posMatchWith(const QString &str, int offset) const
{
    return (_pos + offset >= 0 && _pos + offset + str.length() - 1 < _erbData.length()
        && _erbData.mid(_pos + offset, str.length()) == str);
}


void ErbParser::parsePercentTag()
{
    if (!posMatchWith("<%")) {
        return;
    }
    _pos += 2;
    _startTag = "<%";

    _srcCode += QLatin1String("  ");  // Appends indent
    QString str;
    QChar c = _erbData[_pos++];
    if (c == QLatin1Char('#')) {  // <%#
        _startTag += c;
        if (posMatchWith("include ") || posMatchWith("include\t")) {
            _startTag += QLatin1String("include");
            // Outputs include-macro
            _incCode += QLatin1Char('#');
            QPair<QString, QString> p = parseEndPercentTag();
            _incCode += p.first;
            _incCode += QLatin1Char('\n');
        } else {
            // Outputs comments
            _srcCode += QLatin1String("/*");
            QPair<QString, QString> p = parseEndPercentTag();
            _srcCode += p.first;
            _srcCode += QLatin1String("*/\n");
        }

    } else if (c == QLatin1Char('=')) {
        _startTag += c;
        if (posMatchWith("=$")) {  // <%==$
            _startTag += QLatin1String("=$");
            _pos += 2;
            // Outputs 'echo' the export value
            QPair<QString, QString> p = parseEndPercentTag();
            if (!p.first.isEmpty()) {
                if (p.second.isEmpty()) {
                    _srcCode += QLatin1String("techoex(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(");\n");
                } else {
                    _srcCode += QLatin1String("techoex2(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(", (");
                    _srcCode += semicolonTrim(p.second);
                    _srcCode += QLatin1String("));\n");
                }
            }

        } else if (posMatchWith("$")) {  // <%=$
            _startTag += "$";
            ++_pos;
            // Outputs 'eh' the export value
            QPair<QString, QString> p = parseEndPercentTag();
            if (!p.first.isEmpty()) {
                if (p.second.isEmpty()) {
                    _srcCode += QLatin1String("tehex(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(");\n");
                } else {
                    _srcCode += QLatin1String("tehex2(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(", (");
                    _srcCode += semicolonTrim(p.second);
                    _srcCode += QLatin1String("));\n");
                }
            }

        } else if (posMatchWith("=")) {  // <%==
            _startTag += QLatin1Char('=');
            ++_pos;
            // Outputs the value
            QPair<QString, QString> p = parseEndPercentTag();
            if (!p.first.isEmpty()) {
                if (p.second.isEmpty()) {
                    _srcCode += QLatin1String("echo(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(");\n");
                } else {
                    _srcCode += QLatin1String("{ QString ___s(fromValue(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(")); if (___s.isEmpty()) { echo(");
                    _srcCode += semicolonTrim(p.second);
                    _srcCode += QLatin1String("); } else { echo(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String("); }}\n");
                }
            }

        } else {  // <%=
            // Outputs the escaped value
            QPair<QString, QString> p = parseEndPercentTag();
            if (!p.first.isEmpty()) {
                if (p.second.isEmpty()) {
                    _srcCode += QLatin1String("eh(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(");\n");
                } else {
                    _srcCode += QLatin1String("{ QString ___s(fromValue(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String(")); if (___s.isEmpty()) { eh(");
                    _srcCode += semicolonTrim(p.second);
                    _srcCode += QLatin1String("); } else { eh(");
                    _srcCode += semicolonTrim(p.first);
                    _srcCode += QLatin1String("); }}\n");
                }
            }
        }

    } else {  // <%
        --_pos;
        QPair<QString, QString> p = parseEndPercentTag();
        str = p.first.trimmed();
        if (!str.endsWith(';') && !str.endsWith('{')) {
            str += QLatin1Char(';');
        }
        // Raw codes
        _srcCode += str;
        _srcCode += QLatin1Char('\n');
    }
}


QPair<QString, QString> ErbParser::parseEndPercentTag()
{
    QString string;
    QString defaultVal;
    bool defaultFlag = false;

    while (_pos < _erbData.length()) {
        if (posMatchWith("%>")) {
            _pos += 2;
            QChar c = _erbData[_pos - 3];
            if (c == QLatin1Char('-') || c == QLatin1Char('+')) {  // -%> or +%>
                if (defaultFlag) {
                    defaultVal.chop(1);
                } else {
                    string.chop(1);
                }

                if (c == QLatin1Char('-'))
                    skipWhiteSpacesAndNewLineCode();

            } else if (_trimMode == NormalTrim || _trimMode == StrongTrim) {  // NormalTrim:1
                if (_startTag == QLatin1String("<%") || _startTag.startsWith("<%#")) {
                    skipWhiteSpacesAndNewLineCode();
                }

            } else if (_trimMode == TrimOff) {  // TrimOff:0
                // do not skip whitespaces
            } else {
                qCritical("Invalid arguments: trim mode: %d", _trimMode);
            }
            break;
        }

        if (posMatchWith("%|%")) {
            defaultFlag = true;
            _pos += 3;
        }

        QChar c = _erbData[_pos];
        if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
            if (defaultFlag) {
                defaultVal += parseQuote();
            } else {
                string += parseQuote();
            }
        } else {
            if (defaultFlag) {
                defaultVal += c;
            } else {
                string += c;
            }
            ++_pos;
        }
    }
    return qMakePair(string, defaultVal.trimmed());
}


void ErbParser::skipWhiteSpacesAndNewLineCode()
{
    // Skip white-spaces and new line code
    int p = _pos;
    while (_pos < _erbData.length()) {
        QChar c = _erbData[_pos++];
        if (c == QLatin1Char('\n')) {
            break;
        }

        if (!c.isSpace() || c.unicode() >= 128) {
            _pos = p;  // no skip
            break;
        }
    }
}


QString ErbParser::parseQuote()
{
    QChar m = _erbData[_pos];  // first quote
    if (m != QLatin1Char('\'') && m != QLatin1Char('"')) {
        return QString();
    }
    ++_pos;

    QString quote = m;
    while (_pos < _erbData.length()) {
        quote += _erbData[_pos++];
        if (_erbData[_pos - 1] == m && _erbData[_pos - 2] != QLatin1Char('\\')) {
            break;
        }
    }
    return quote;
}
