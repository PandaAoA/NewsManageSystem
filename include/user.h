#ifndef CAMPUS_USER_H
#define CAMPUS_USER_H
#include "app.h"

const char *account_name(const App *app, int id);
bool update_account(App *app, int id, const char *name, const char *password);
bool users_load(App *app);
void users_clear(App *app);
bool login(App *app, const char *name, const char *password);
bool create_account(App *app, const char *name, const char *password);
bool set_permission(App *app, int id, bool allow);
bool is_admin(const App *app);
bool can_submit(const App *app);
#endif
