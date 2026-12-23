#ifndef CAMPUS_SETTINGS_H
#define CAMPUS_SETTINGS_H
#include "user.h"
bool settings_load(App *app);
bool set_categories(App *app, Categories value);
bool set_settings(App *app, Settings value);
#endif
