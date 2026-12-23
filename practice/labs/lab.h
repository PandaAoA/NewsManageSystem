#ifndef LAB_H
#define LAB_H
#include "comment.h"
#include "extra.h"
#include "workflow.h"
#include "settings.h"
#include "query.h"
#include "storage.h"
#include "tui.h"
#include "image.h"
#include <string.h>

// 检查实验前提，失败时标出具体位置。
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "%s 第 %d 行未满足：%s\n", __FILE__, __LINE__, #test); \
    return false; } } while (0)

bool lab1(App *, bool);
bool lab2(App *, bool);
bool lab3(App *, bool);
bool lab4(App *, bool);
bool lab5(App *, bool);
bool lab6(App *, bool);
bool lab7(App *, bool);
bool lab8(App *, bool);
#endif
