#pragma once
#include "applicationcontroller.h"


// Controller for the release test
class T_CONTROLLER_EXPORT CheckController : public ApplicationController {
    Q_OBJECT
public:
    CheckController() : ApplicationController() { }

public slots:
    void echo();
    void upload();
    void download();
    void counter();
    void chocolate();
    void move();
    void logging();
};
