#ifndef CAMPUS_IMAGE_H
#define CAMPUS_IMAGE_H
#include "user.h"
bool attach_image(const App *app, int id, const char *source);
bool preview_image(int id, bool color, int columns);
bool open_image(int id);
#endif
