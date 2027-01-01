/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <QDateTime>
#include <QLocale>
#include <QUrl>
#include <TFormValidator>
#include <TWebApplication>

// Regular expression of mail addresses
constexpr auto ATOM = R"([a-zA-Z0-9_!#\$\%&'*+/=?\^`{}~|\-]+)";
constexpr auto DOT_ATOM = R"(%1(?:\.%1)*)";  // %1:ATOM
constexpr auto QUOTED = R"(\"(?:[\x20\x23-\x5b\x5d-\x7e]|\\[\x20-\x7e])*\")";
constexpr auto LOCAL = R"((?:%1|%2))";  // %1:DOT_ATOM  %2:QUOTED
constexpr auto ADDR_SPEC = R"(%1@%2)";  // %1:LOCAL  %2:DOT_ATOM

/*!
  \class TFormValidator::RuleEntry
  \brief The RuleEntry class is for internal use only.
*/

TFormValidator::RuleEntry::RuleEntry(const QString &k, int r, bool enable, const QString &msg) :
    key(k),
    rule(r),
    value(enable),
    message(msg)
{
}


TFormValidator::RuleEntry::RuleEntry(const QString &k, int r, int64_t v, const QString &msg) :
    key(k),
    rule(r),
    value((qint64)v),
    message(msg)
{
}


TFormValidator::RuleEntry::RuleEntry(const QString &k, int r, double v, const QString &msg) :
    key(k),
    rule(r),
    value(v),
    message(msg)
{
}


TFormValidator::RuleEntry::RuleEntry(const QString &k, int r, const QRegularExpression &rx, const QString &msg) :
    key(k),
    rule(r),
    value(rx),
    message(msg)
{
}


/*!
  \class TFormValidator
  \brief The TFormValidator class validates the data of forms.

  Create a subclass that sets the rules in the constructor; it can be generated
  by the command "tspawn validator". The rule can be set for each of the keys.
  All of the keys in the data are required by default. To make an item optional,
  disable the rule Tf::ValidationRule::Required.

  \code
  BlogValidator::BlogValidator() : TFormValidator()
  {
      setRule("title", Tf::ValidationRule::Required);
      setRule("title", Tf::ValidationRule::MaxLength, 20);
      setRule("mail", Tf::ValidationRule::EmailAddress, "Bad address.");
      setRule("memo", Tf::ValidationRule::Required, false);   // optional
      setPatternRule("code", QRegularExpression("^[A-Z]{3}$"));
  }

  void BlogController::create()
  {
      auto blog = request().formItems("blog");
      BlogValidator validator;
      if (!validator.validate(blog)) {
          exportValidationErrors(validator);
          texport(blog);
          render("entry");
          return;
      }
      // ...
  }
  \endcode

  The default formats of the date and time, and the default error messages are
  defined in config/validation.ini.
  \sa TActionController::exportValidationErrors(), Tf::ValidationRule
*/

/*!
  Copy constructor.
 */
TFormValidator::TFormValidator(const TFormValidator &other) :
    rules(other.rules),
    errors(other.errors),
    _dateFmt(other._dateFmt),
    _timeFmt(other._timeFmt),
    _dateTimeFmt(other._dateTimeFmt),
    _values(other._values)
{
}

/*!
  Assignment operator.
 */
TFormValidator &TFormValidator::operator=(const TFormValidator &other)
{
    rules = other.rules;
    errors = other.errors;
    _dateFmt = other._dateFmt;
    _timeFmt = other._timeFmt;
    _dateTimeFmt = other._dateTimeFmt;
    _values = other._values;
    return *this;
}

/*!
  Returns the date format for validation, which is set by setDateFormat() or
  specified in config/validation.ini.
*/
QString TFormValidator::dateFormat() const
{
    return (_dateFmt.isEmpty()) ? Tf::app()->validationSettings().value("DateFormat").toString() : _dateFmt;
}

/*!
  Returns the time format for validation, which is set by setTimeFormat() or
  specified in config/validation.ini.
*/
QString TFormValidator::timeFormat() const
{
    return (_timeFmt.isEmpty()) ? Tf::app()->validationSettings().value("TimeFormat").toString() : _timeFmt;
}

/*!
  Returns the date and time format for validation, which is set by
  setDateTimeFormat() or specified in config/validation.ini.
*/
QString TFormValidator::dateTimeFormat() const
{
    return (_dateTimeFmt.isEmpty()) ? Tf::app()->validationSettings().value("DateTimeFormat").toString() : _dateTimeFmt;
}

/*!
  Sets the \a rule for the \a key and its error message to \a errorMessage. If
  \a errorMessage is empty, the default message of config/validation.ini is used.
  If \a enable is false, the rule is disabled.

  This function is for the rules without a value: Required, EmailAddress, Url,
  Date, Time and DateTime.
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, bool enable, const QString &errorMessage)
{
    // arg check
    switch (rule) {
    case Tf::ValidationRule::MaxLength:
    case Tf::ValidationRule::MinLength:
    case Tf::ValidationRule::IntMax:
    case Tf::ValidationRule::IntMin:
    case Tf::ValidationRule::DoubleMax:
    case Tf::ValidationRule::DoubleMin:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use another setRule method.", key, (int)rule);
        return;

    case Tf::ValidationRule::Pattern:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use setPatternRule method.", key, (int)rule);
        return;
    default:
        break;
    }

    removeRule(key, rule);
    rules.prepend(RuleEntry(key, (int)rule, enable, (errorMessage.isEmpty() ? Tf::app()->validationErrorMessage((int)rule) : errorMessage)));
}

/*!
  Sets the \a rule for the \a key with the value \a val and its error message to
  \a errorMessage. This function is for the rules MaxLength, MinLength, IntMax,
  IntMin, DoubleMax and DoubleMin.

  \code
  setRule("age", Tf::ValidationRule::IntMin, 20, "Too young.");
  \endcode
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, int val, const QString &errorMessage)
{
    setRule(key, rule, (int64_t)val, errorMessage);
}

/*!
  This is an overloaded function.
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, int64_t val, const QString &errorMessage)
{
    // arg check
    switch (rule) {
    case Tf::ValidationRule::Required:
    case Tf::ValidationRule::EmailAddress:
    case Tf::ValidationRule::Url:
    case Tf::ValidationRule::Date:
    case Tf::ValidationRule::Time:
    case Tf::ValidationRule::DateTime:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use another setRule method.", key, (int)rule);
        return;

    case Tf::ValidationRule::Pattern:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use setPatternRule method.", key, (int)rule);
        return;
    default:
        break;
    }

    removeRule(key, rule);
    rules.prepend(RuleEntry(key, (int)rule, val, (errorMessage.isEmpty() ? Tf::app()->validationErrorMessage((int)rule) : errorMessage)));
}

/*!
  This is an overloaded function for the rules DoubleMax and DoubleMin.
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, float val, const QString &errorMessage)
{
    setRule(key, rule, (double)val, errorMessage);
}

/*!
  This is an overloaded function for the rules DoubleMax and DoubleMin.
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, double val, const QString &errorMessage)
{
    // arg check
    switch (rule) {
    case Tf::ValidationRule::Required:
    case Tf::ValidationRule::MaxLength:
    case Tf::ValidationRule::MinLength:
    case Tf::ValidationRule::IntMax:
    case Tf::ValidationRule::IntMin:
    case Tf::ValidationRule::EmailAddress:
    case Tf::ValidationRule::Url:
    case Tf::ValidationRule::Date:
    case Tf::ValidationRule::Time:
    case Tf::ValidationRule::DateTime:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use another setRule method.", key, (int)rule);
        return;

    case Tf::ValidationRule::Pattern:
        Tf::warn("Validation: Bad rule spedified [key:{}  rule:{}]. Use setPatternRule method.", key, (int)rule);
        return;
    default:
        break;
    }

    removeRule(key, rule);
    rules.prepend(RuleEntry(key, (int)rule, val, (errorMessage.isEmpty() ? Tf::app()->validationErrorMessage((int)rule) : errorMessage)));
}

/*!
  This is an overloaded function. Enables the \a rule, which must be one without
  a value, for the \a key and sets its error message to \a errorMessage.
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, const QString &errorMessage)
{
    setRule(key, rule, true, errorMessage);
}

/*!
  This is an overloaded function. The \a errorMessage is translated by
  QObject::tr().
*/
void TFormValidator::setRule(const QString &key, Tf::ValidationRule rule, const char *errorMessage)
{
    setRule(key, rule, true, QObject::tr(errorMessage));
}

/*!
  Sets the rule that the value of the \a key must match the regular expression
  \a rx, and sets its error message to \a errorMessage. If a part of the value
  matches, it is regarded as valid; to match the entire value, use the anchors
  ^ and $.
*/
void TFormValidator::setPatternRule(const QString &key, const QRegularExpression &rx, const QString &errorMessage)
{
    removeRule(key, Tf::ValidationRule::Pattern);
    rules.prepend(RuleEntry(key, (int)Tf::ValidationRule::Pattern, rx, (errorMessage.isEmpty() ? Tf::app()->validationErrorMessage((int)Tf::ValidationRule::Pattern) : errorMessage)));
}

/*!
  Validates the \a map by the rules. Returns true if there is no validation error;
  otherwise returns false.

  All of the keys in \a map are required by default, i.e. an empty value is an
  error, unless the rule is disabled:
  \code
  setRule("xxx", Tf::ValidationRule::Required, false);
  \endcode
  The other rules are applied only to the values that are not empty.
  \sa errorMessages(), validationErrorKeys()
*/
bool TFormValidator::validate(const QVariantMap &map)
{
    _values = map;
    errors.clear();

    // Add default rules, Tf::Required.
    QString msg = Tf::app()->validationErrorMessage((int)Tf::ValidationRule::Required);
    for (auto &k : (const QStringList &)map.keys()) {
        if (!containsRule(k, Tf::ValidationRule::Required)) {
            rules.append(RuleEntry(k, (int)Tf::ValidationRule::Required, true, msg));
        }
    }

    for (auto &r : (const QList<RuleEntry> &)rules) {
        QString str = map.value(r.key).toString();  // value string

        if (str.isEmpty()) {
            bool req = r.value.toBool();
            if (r.rule == (int)Tf::ValidationRule::Required && req) {
                tSystemDebug("validation error: required parameter is empty, key:{}", r.key);
                errors << qMakePair(r.key, r.rule);
            }
        } else {
            bool ok1, ok2;
            tSystemDebug("validating key:{} value: {}", r.key, str);
            switch (r.rule) {
            case (int)Tf::ValidationRule::Required:
                break;

            case (int)Tf::ValidationRule::MaxLength: {
                int max = r.value.toInt(&ok2);
                if (!ok2 || str.length() > max) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::MinLength: {
                int min = r.value.toInt(&ok2);
                if (!ok2 || str.length() < min) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::IntMax: {
                int64_t n = str.toLongLong(&ok1);
                int64_t max = r.value.toLongLong(&ok2);
                if (!ok1 || !ok2 || n > max) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::IntMin: {
                int64_t n = str.toLongLong(&ok1);
                int64_t min = r.value.toLongLong(&ok2);
                if (!ok1 || !ok2 || n < min) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::DoubleMax: {
                double n = str.toDouble(&ok1);
                double max = r.value.toDouble(&ok2);
                if (!ok1 || !ok2 || n > max) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::DoubleMin: {
                double n = str.toDouble(&ok1);
                double min = r.value.toDouble(&ok2);
                if (!ok1 || !ok2 || n < min) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            case (int)Tf::ValidationRule::EmailAddress: {  // refer to RFC5321
                if (r.value.toBool()) {
                    static const QString dotAtom = QString(DOT_ATOM).arg(ATOM);
                    static const QString local = QString(LOCAL).arg(dotAtom, QUOTED);
                    static const QRegularExpression re("^" + QString(ADDR_SPEC).arg(local, dotAtom) + "$");
                    auto match = re.match(str);
                    if (!match.hasMatch()) {
                        errors << qMakePair(r.key, r.rule);
                    }
                }
                break;
            }

            case (int)Tf::ValidationRule::Url: {
                if (r.value.toBool()) {
                    QUrl url(str, QUrl::StrictMode);
                    if (!url.isValid()) {
                        errors << qMakePair(r.key, r.rule);
                    }
                }
                break;
            }

            case (int)Tf::ValidationRule::Date: {
                if (r.value.toBool()) {
                    QDate date = QLocale().toDate(str, dateFormat());
                    if (!date.isValid()) {
                        errors << qMakePair(r.key, r.rule);
                        tSystemDebug("Validation error: Date format: {}", dateFormat());
                    }
                }
                break;
            }

            case (int)Tf::ValidationRule::Time: {
                if (r.value.toBool()) {
                    QTime time = QLocale().toTime(str, timeFormat());
                    if (!time.isValid()) {
                        errors << qMakePair(r.key, r.rule);
                        tSystemDebug("Validation error: Time format: {}", timeFormat());
                    }
                }
                break;
            }

            case (int)Tf::ValidationRule::DateTime: {
                if (r.value.toBool()) {
                    QDateTime dt = QLocale().toDateTime(str, dateTimeFormat());
                    if (!dt.isValid()) {
                        errors << qMakePair(r.key, r.rule);
                        tSystemDebug("Validation error: DateTime format: {}", dateTimeFormat());
                    }
                }
                break;
            }

            case (int)Tf::ValidationRule::Pattern: {
                QRegularExpression rx = r.value.toRegularExpression();
                auto match = rx.match(str);
                if (!rx.isValid() || !(match.hasMatch() && !match.hasPartialMatch())) {
                    errors << qMakePair(r.key, r.rule);
                }
                break;
            }

            default:
                tSystemError("Internal Error, invalid rule: {}  [{}:{}]", r.rule, __FILE__, __LINE__);
                break;
            }
        }
    }
    return errors.isEmpty();
}

/*!
  Returns true if there is a validation error; otherwise returns false. Call this
  after validate().
*/
bool TFormValidator::hasValidationError() const
{
    return !errors.isEmpty();
}

/*!
  Returns true if there is a validation error for the \a key; otherwise returns
  false.
*/
bool TFormValidator::isValidationError(const QString &key) const
{
    for (auto &err : errors) {
        if (err.first == key) {
            return true;
        }
    }
    return false;
}

/*!
  Returns the list of the keys that have a validation error. Call this after
  validate().
*/
QStringList TFormValidator::validationErrorKeys() const
{
    QStringList ret;
    for (auto &err : errors) {
        ret << err.first;
    }
    return ret;
}

/*!
  Returns the rule that the value of the \a key violated. If there is no error for
  the \a key, Tf::ValidationRule::Required is returned; check it by
  isValidationError() before.
*/
Tf::ValidationRule TFormValidator::errorRule(const QString &key) const
{
    for (auto &err : errors) {
        if (err.first == key) {
            return (Tf::ValidationRule)err.second;
        }
    }
    return Tf::ValidationRule::Required;
}

/*!
  Returns the error message set for the \a key and the \a rule.
*/
QString TFormValidator::message(const QString &key, Tf::ValidationRule rule) const
{
    for (auto &r : rules) {
        if (r.key == key && r.rule == (int)rule) {
            return r.message;
        }
    }
    return QString();
}

/*!
  Returns the error message for the \a key. Call this after validate().
*/
QString TFormValidator::errorMessage(const QString &key) const
{
    return message(key, errorRule(key));
}

/*!
  Returns the error messages of all validation errors. Call this after
  validate().
*/
QStringList TFormValidator::errorMessages() const
{
    QStringList msgs;
    for (auto &err : errors) {
        QString m = message(err.first, (Tf::ValidationRule)err.second);
        if (!m.isEmpty())
            msgs.prepend(m);
    }
    return msgs;
}

/*!
  Returns the value of the \a key in the data passed to validate(), or
  \a defaultValue if there is no such key.
*/
QString TFormValidator::value(const QString &key, const QString &defaultValue) const
{
    return _values.value(key, defaultValue).toString();
}

/*!
  Returns true if the \a rule is set for the \a key; otherwise returns false.
*/
bool TFormValidator::containsRule(const QString &key, Tf::ValidationRule rule) const
{
    for (auto &r : rules) {
        if (r.key == key && r.rule == (int)rule) {
            return true;
        }
    }
    return false;
}

/*!
  Removes the \a rule for the \a key.
*/
void TFormValidator::removeRule(const QString &key, Tf::ValidationRule rule)
{
    for (QMutableListIterator<RuleEntry> i(rules); i.hasNext();) {
        const RuleEntry &r = i.next();
        if (r.key == key && r.rule == (int)rule) {
            i.remove();
        }
    }
}

/*!
  Sets a custom validation error of the \a key with the message \a errorMessage.
  Call this after validate(), because it clears the errors.

  \code
  if (validator.validate(user) && User::exists(user["name"].toString())) {
      validator.setValidationError("name", "This name is already used.");
  }
  \endcode
*/
void TFormValidator::setValidationError(const QString &key, const QString &errorMessage)
{
    errors << qMakePair(key, (int)Tf::ValidationRule::Custom);
    rules.append(RuleEntry(key, (int)Tf::ValidationRule::Custom, "dummy", errorMessage));
}

/*!
  \fn TFormValidator::TFormValidator()
  Constructor.
*/

/*!
  \fn virtual TFormValidator::~TFormValidator()
  Destructor.
*/

/*!
  \fn void TFormValidator::setDateFormat(const QString &format)
  Sets the date format for the rule Date to \a format. See QLocale::toDate().
*/

/*!
  \fn void TFormValidator::setTimeFormat(const QString &format)
  Sets the time format for the rule Time to \a format. See QLocale::toTime().
*/

/*!
  \fn void TFormValidator::setDateTimeFormat(const QString &format)
  Sets the date and time format for the rule DateTime to \a format. See
  QLocale::toDateTime().
*/
