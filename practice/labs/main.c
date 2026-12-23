#include "lab.h"

int main(int argc, char **argv)
{
    if (argc < 2 || strlen(argv[1]) != 1 || !strchr("12345678", argv[1][0])) return 1;
    bool (*labs[])(App *, bool) = {lab1, lab2, lab3, lab4, lab5, lab6, lab7, lab8};
    bool alt = argc == 3;
    printf("实验 %s · %s\n", argv[1], alt ? "改变条件" : "原始条件");
    App app = {0};
    bool ok = news_load(&app.news, "news.txt") && archive_load(&app.archive)
        && users_load(&app) && settings_load(&app) && comments_load(&app)
        && extras_load(&app) && reconcile(&app);
    if (ok) ok = labs[argv[1][0] - '1'](&app, alt);
    else fprintf(stderr, "加载失败，请检查数据副本。\n");
    extras_clear(&app);
    comments_clear(&app);
    news_clear(&app.archive);
    users_clear(&app);
    news_clear(&app.news);
    return !ok;
}
