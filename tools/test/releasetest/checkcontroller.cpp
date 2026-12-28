#include "checkcontroller.h"
#include <TMultipartFormData>
#include <TWebApplication>

static const QMap<Tf::HttpMethod, QString> methods = {
    {Tf::Get, "GET"},
    {Tf::Post, "POST"},
    {Tf::Put, "PUT"},
};


// Returns the contents of the request
void CheckController::echo()
{
    QJsonObject json;
    json["method"] = methods.value(httpRequest().method());
    json["query"] = httpRequest().queryItemValue("q");
    json["form"] = httpRequest().formItemValue("f");
    json["json"] = httpRequest().jsonData().object();
    renderJson(json);
}


// Saves the uploaded file, which is sent by download()
void CheckController::upload()
{
    bool res = httpRequest().multipartFormData().renameUploadedFile("file", Tf::app()->webRootPath() + "tmp/uploaded", true);
    renderText(res ? "uploaded" : "failed");
}


void CheckController::download()
{
    sendFile(Tf::app()->webRootPath() + "tmp/uploaded", "application/octet-stream");
}


// Counts the accesses in the session
void CheckController::counter()
{
    int count = session().value("count").toInt() + 1;
    session().insert("count", count);
    renderText("count=" + QString::number(count));
}


void CheckController::chocolate()
{
    addCookie("check", "chocolate");
    renderText("cookie=" + httpRequest().cookie("check"));
}


void CheckController::move()
{
    redirect(QUrl("/check/echo?q=redirected"));
}


void CheckController::logging()
{
    Tf::info("releasetest {}", 12345);
    renderText("logged");
}

// Don't remove below this line
T_DEFINE_CONTROLLER(CheckController)
