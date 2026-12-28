#include "toauth2client.h"
#include "thttpclient.h"
#include "thttputility.h"
#include <QMap>
#include <THttpRequest>

/*!
  \class TOAuth2Client
  \brief The TOAuth2Client class provides an implementation of the
  Authorization Code Grant flow in OAuth2 authentication methods.

  \code
  // Redirects the browser to the authorization server
  void AccountController::oauth()
  {
      QString state = createState();  // Random string of the application
      session().insert("state", state);

      TOAuth2Client client(CLIENT_ID, CLIENT_SECRET);
      QUrl url = client.startAuthorization(QUrl("https://example.com/oauth/authorize"),
          {"read"}, state, QUrl("https://myapp.example.com/account/callback"));
      redirect(url);
  }

  // Called back from the authorization server
  void AccountController::callback()
  {
      auto params = httpRequest().allParameters();
      if (params["state"].toString() != session().value("state").toString()) {
          renderErrorResponse(Tf::Forbidden);
          return;
      }

      TOAuth2Client client(CLIENT_ID, CLIENT_SECRET);
      QString token = client.requestAccessToken(
          QUrl("https://example.com/oauth/access_token"), params["code"].toString());
  }
  \endcode
  \sa https://tools.ietf.org/html/rfc6749, THttpClient
*/

const QMap<QString, int> oauth2ErrorCode = {
    {QString("invalid_request"), TOAuth2Client::InvalidRequest},
    {QString("invalid_client"), TOAuth2Client::InvalidClient},
    {QString("invalid_grant"), TOAuth2Client::InvalidGrant},
    {QString("unauthorized_client"), TOAuth2Client::UnauthorizedClient},
    {QString("unsupported_grant_type"), TOAuth2Client::UnsupportedGrantType},
    {QString("access_denied"), TOAuth2Client::AccessDenied},
    {QString("unsupported_response_type"), TOAuth2Client::UnsupportedResponseType},
    {QString("invalid_scope"), TOAuth2Client::InvalidScope},
    {QString("server_error"), TOAuth2Client::ServerError},
    {QString("temporarily_unavailable"), TOAuth2Client::TemporarilyUnavailable},
};


/*!
  Constructs a client with the client ID \a clientId and the client secret
  \a clientSecret, which were issued by the authorization server.
*/
TOAuth2Client::TOAuth2Client(const QString &clientId, const QString &clientSecret) :
    _clientId(clientId),
    _clientSecret(clientSecret)
{
}

/*!
  Sends an authorization request to the authorization endpoint \a requestUrl of
  the server and returns the URL to which the browser should be redirected, i.e.\
  the value of the Location header of the response. If it fails, returns an
  empty URL.

  The \a scopes are the requested permissions, the \a state is a random string to
  prevent CSRF, which must be compared with the parameter "state" in the
  callback, and the \a redirect is the URL of the callback. The \a parameters are
  added to the query. The timeout is \a msecs milliseconds.
  \sa errorCode(), networkError()
*/
QUrl TOAuth2Client::startAuthorization(const QUrl &requestUrl, const QStringList &scopes, const QString &state, const QUrl &redirect, const QVariantMap &parameters, int msecs)
{
    THttpClient client;
    QString querystr;
    QUrl url = requestUrl;

    querystr += QLatin1String("response_type=code");
    querystr += QLatin1String("&client_id=");
    querystr += _clientId;

    if (!scopes.isEmpty()) {
        querystr += QLatin1String("&scope=");
        querystr += scopes.join(" ");
    }

    if (!redirect.isEmpty()) {
        querystr += QLatin1String("&redirect_uri=");
        querystr += redirect.toString(QUrl::None);
    }

    if (!state.isEmpty()) {
        querystr += QLatin1String("&state=");
        querystr += state;
    }

    for (auto it = parameters.begin(); it != parameters.end(); ++it) {
        querystr += QLatin1Char('&');
        querystr += it.key();
        querystr += QLatin1Char('=');
        querystr += it.value().toString();
    }
    url.setQuery(querystr);

    auto *reply = client.get(url, msecs);
    _networkError = reply->error();
    QByteArray location = reply->rawHeader("Location");

    auto query = QUrl(location).query(QUrl::FullyDecoded).toLatin1();
    auto params = THttpUtility::fromFormUrlEncoded(query);
    for (auto &p : params) {
        if (p.first == QStringLiteral("error")) {
            _errorCode = (ErrorCode)oauth2ErrorCode.value(p.second, TOAuth2Client::UnknownError);
        }

        if (p.first == QStringLiteral("error_description")) {
            tError() << "OAuth2 error response. error_description:" << p.second;
        }
    }
    return QUrl(THttpUtility::fromUrlEncoding(location));
}

/*!
  Requests an access token from the token endpoint \a requestUrl of the
  authorization server by the authorization \a code received in the callback, and
  returns the token. If it fails, returns an empty string.

  The \a parameters, such as "redirect_uri", are added to the request. The timeout
  is \a msecs milliseconds.

  \note The response must be in the format application/x-www-form-urlencoded.
  A response in JSON isn't parsed; for a server which returns JSON only, send the
  request by THttpClient.
  \sa errorCode(), networkError()
*/
QString TOAuth2Client::requestAccessToken(const QUrl &requestUrl, const QString &code, const QVariantMap &parameters, int msecs)
{
    QString token;
    THttpClient client;
    QByteArray query;
    QNetworkRequest request(requestUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");

    query += "grant_type=authorization_code";
    query += "&code=";
    query += THttpUtility::toUrlEncoding(code);
    query += "&client_id=";
    query += THttpUtility::toUrlEncoding(_clientId);

    if (!_clientSecret.isEmpty()) {
        query += "&client_secret=";
        query += THttpUtility::toUrlEncoding(_clientSecret);
    }

    for (auto it = parameters.begin(); it != parameters.end(); ++it) {
        query += '&';
        query += it.key().toLatin1();
        query += '=';
        query += THttpUtility::toUrlEncoding(it.value().toString());
    }

    auto *reply = client.post(request, query, msecs);
    _networkError = reply->error();
    QByteArray body = reply->readAll();

    auto params = THttpUtility::fromFormUrlEncoded(body);
    for (auto &p : params) {
        if (p.first == QStringLiteral("access_token")) {
            token = p.second;
        }

        if (p.first == QStringLiteral("error")) {
            _errorCode = (ErrorCode)oauth2ErrorCode.value(p.second, TOAuth2Client::UnknownError);
        }

        if (p.first == QStringLiteral("error_description")) {
            tError() << "OAuth2 error response. error_description:" << p.second;
        }
    }
    return token;
}

/*!
  \fn TOAuth2Client::ErrorCode TOAuth2Client::errorCode()
  Returns the error code of the response from the authorization server.
*/

/*!
  \fn QNetworkReply::NetworkError TOAuth2Client::networkError() const
  Returns the network error of the last request.
*/
