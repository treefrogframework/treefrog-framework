/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TAbstractUser>
#include <TAccessValidator>
#include <TActionContext>
#include <TActionController>
#include <TSystemGlobal>


/*!
  \class TAccessValidator
  \brief The TAccessValidator class validates the access of users to actions.

  TActionController inherits this class. Set the rules in
  TActionController::setAccessRules(), and call
  TActionController::validateAccess() in preFilter() to validate them.
  The rules are evaluated in the order in which they were added, and the first
  rule that matches both the user and the active action is applied. If no rule
  matches, the default rule is applied, which allows the access unless
  setDenyDefault() is called.

  A user is identified by TAbstractUser::identityKey() and
  TAbstractUser::groupKey().

  \code
  void BlogController::setAccessRules()
  {
      setDenyDefault();
      setAllowUnauthenticatedUser(QStringList {"index", "show"});
      setAllowGroup("admin", QStringList {"index", "show", "create", "remove"});
      setAllowUser("user1", "index");
  }
  \endcode
  \sa TAbstractUser, TActionController::setAccessRules(), TActionController::validateAccess()
*/

/*!
  Constructor.
*/
TAccessValidator::TAccessValidator()
{
}

/*!
  Allows the users of the group \a groupKey to access the \a action.
*/
void TAccessValidator::setAllowGroup(const QString &groupKey, const QString &action)
{
    accessRules << AccessRule(AccessRule::Group, groupKey, action, true);
}

/*!
  Allows the users of the group \a groupKey to access the \a actions.
*/
void TAccessValidator::setAllowGroup(const QString &groupKey, const QStringList &actions)
{
    addRules(AccessRule::Group, groupKey, actions, true);
}

/*!
  Denies the users of the group \a groupKey access to the \a action.
*/
void TAccessValidator::setDenyGroup(const QString &groupKey, const QString &action)
{
    accessRules << AccessRule(AccessRule::Group, groupKey, action, false);
}

/*!
  Denies the users of the group \a groupKey access to the \a actions.
*/
void TAccessValidator::setDenyGroup(const QString &groupKey, const QStringList &actions)
{
    addRules(AccessRule::Group, groupKey, actions, false);
}

/*!
  Allows the user with the identity \a identityKey to access the \a action.
*/
void TAccessValidator::setAllowUser(const QString &identityKey, const QString &action)
{
    accessRules << AccessRule(AccessRule::User, identityKey, action, true);
}

/*!
  Allows the user with the identity \a identityKey to access the \a actions.
*/
void TAccessValidator::setAllowUser(const QString &identityKey, const QStringList &actions)
{
    addRules(AccessRule::User, identityKey, actions, true);
}

/*!
  Denies the user with the identity \a identityKey access to the \a action.
*/
void TAccessValidator::setDenyUser(const QString &identityKey, const QString &action)
{
    accessRules << AccessRule(AccessRule::User, identityKey, action, false);
}

/*!
  Denies the user with the identity \a identityKey access to the \a actions.
*/
void TAccessValidator::setDenyUser(const QString &identityKey, const QStringList &actions)
{
    addRules(AccessRule::User, identityKey, actions, false);
}

/*!
  Allows unauthenticated users, i.e. users who are not logged in, to access the
  \a action.
*/
void TAccessValidator::setAllowUnauthenticatedUser(const QString &action)
{
    accessRules << AccessRule(AccessRule::UnauthenticatedUser, QString(), action, true);
}

/*!
  Allows unauthenticated users, i.e. users who are not logged in, to access the
  \a actions.
*/
void TAccessValidator::setAllowUnauthenticatedUser(const QStringList &actions)
{
    addRules(AccessRule::UnauthenticatedUser, QString(), actions, true);
}

/*!
  Denies unauthenticated users, i.e. users who are not logged in, access to the
  \a action.
*/
void TAccessValidator::setDenyUnauthenticatedUser(const QString &action)
{
    accessRules << AccessRule(AccessRule::UnauthenticatedUser, QString(), action, false);
}

/*!
  Denies unauthenticated users, i.e. users who are not logged in, access to the
  \a actions.
*/
void TAccessValidator::setDenyUnauthenticatedUser(const QStringList &actions)
{
    addRules(AccessRule::UnauthenticatedUser, QString(), actions, false);
}

/*!
  Adds an access rule to the list for each of the \a actions.
*/
void TAccessValidator::addRules(int type, const QString &key, const QStringList &actions, bool allow)
{
    for (auto &act : actions) {
        accessRules << AccessRule(type, key, act, allow);
    }
}

/*!
  Returns true if the \a user is allowed to access the active action of the
  \a controller; otherwise returns false. If \a user is null or its
  identityKey() is empty, only the rules for unauthenticated users are
  evaluated; otherwise only the rules for users and groups are evaluated.
  If no rule has been set, the default is returned with a warning message.
*/
bool TAccessValidator::validate(const TAbstractUser *user, const TActionController *controller) const
{
    bool ret = allowDefault;
    Q_ASSERT(controller);

    if (accessRules.isEmpty()) {
        Tf::warn("No rule for access validation: {}", controller->className());
        return ret;
    }

    if (!user || user->identityKey().isEmpty()) {
        // Searches a access rule for an unauthenticated user
        for (const auto &rule : accessRules) {
            if (rule.type == AccessRule::UnauthenticatedUser
                && rule.action == controller->activeAction()) {
                ret = rule.allow;
                break;
            }
        }
        if (ret) {
            tSystemDebug("Access '{}' action by an unauthenticated user : Allow", controller->activeAction());
        } else {
            tSystemWarn("Access '{}' action by an unauthenticated user : Deny", controller->activeAction());
        }

    } else {
        for (const auto &rule : accessRules) {
            if (rule.action == controller->activeAction()
                && ((rule.type == AccessRule::User && rule.key == user->identityKey())
                    || (!user->groupKey().isEmpty() && rule.key == user->groupKey()))) {
                ret = rule.allow;
                break;
            }
        }
        if (ret) {
            tSystemDebug("Access '{}' action by '{}' user : Allow", controller->activeAction(), user->identityKey());
        } else {
            tSystemWarn("Access '{}' action by '{}' user : Deny", controller->activeAction(), user->identityKey());
        }
    }

    return ret;
}

/*!
  Removes all access rules and resets the default rule, which allows all
  accesses.
*/
void TAccessValidator::clear()
{
    accessRules.clear();
    allowDefault = true;
}


/*!
  \fn void TAccessValidator::setAllowDefault(bool allow)
  Sets the default rule, which is applied if no other rule matches. If \a allow
  is true, the access is allowed; otherwise it is denied. By default the access
  is allowed.
*/

/*!
  \fn void TAccessValidator::setDenyDefault(bool deny)
  Sets the default rule, which is applied if no other rule matches. If \a deny
  is true, the access is denied; otherwise it is allowed.
*/

/*!
  \class TAccessValidator::AccessRule
  The AccessRule class is for internal use only.
*/
