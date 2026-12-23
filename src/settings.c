#include "settings.h"
#include "storage.h"
#include <errno.h>
#include <string.h>

/* 检查分类是否重复或全部停用 */
static bool valid_categories(Categories value)
{
    bool seen[4] = {false};
    for (int i = 0; i < 3; ++i) {
        int id = value.order[i];
        if (id < 1 || id > 3 || seen[id]) return false;
        seen[id] = true;
    }
    /* 保留至少一个可投稿分类，防止录入流程无选项可选。 */
    return !value.disabled[1] || !value.disabled[2] || !value.disabled[3];
}

/* 保存分类顺序和启用状态 */
static bool write_categories(FILE *out, const void *data)
{
    const Categories *c = data;
    return fprintf(out, "%d%d%d\t%d%d%d\n", c->order[0], c->order[1], c->order[2],
                   c->disabled[1], c->disabled[2], c->disabled[3]) > 0;
}

/* 保存分页和排序设置 */
static bool write_settings(FILE *out, const void *data)
{
    const Settings *s = data;
    return fprintf(out, "%d\t%d\t%d\n", s->page_size, s->by_author, s->descending) > 0;
}

/* 检查并更新分类设置 */
bool set_categories(App *app, Categories value)
{
    if (!is_admin(app) || !valid_categories(value) ||
        !save_file("categories.txt", write_categories, &value)) return false;
    app->categories = value;
    return true;
}

/* 检查并更新显示设置 */
bool set_settings(App *app, Settings value)
{
    if (!is_admin(app) || value.page_size < 1 || value.page_size > 50 ||
        !save_file("settings.txt", write_settings, &value)) return false;
    app->settings = value;
    return true;
}

/* 读取分类或显示设置文件 */
static bool load_config(App *app, bool categories)
{
    const char *path = categories ? "categories.txt" : "settings.txt";
    FILE *in = fopen(path, "rb");
    // 第一次启动可能还没有设置文件
    if (!in) return errno == ENOENT;
    char line[32];
    size_t len = fread(line, 1, sizeof line - 1, in);
    bool ok = !ferror(in) && feof(in) && !memchr(line, 0, len);
    if (fclose(in)) ok = false;
    if (len && line[len-1] == '\n') --len;
    if (len && line[len-1] == '\r') --len;
    line[len] = '\0';
    char *tab = strchr(line, '\t');
    if (!ok || !tab) return false;
    *tab++ = '\0';
    if (categories) {
        if (strlen(line) != 3 || strlen(tab) != 3 || strspn(tab, "01") != 3) return false;
        for (int i = 0; i < 3; ++i) {
            app->categories.order[i] = line[i] - '0';
            app->categories.disabled[i+1] = tab[i] == '1';
        }
        return valid_categories(app->categories);
    }
    int size = number(line);
    if (size < 1 || size > 50 || strlen(tab) != 3 || tab[1] != '\t' ||
        !strchr("01", tab[0]) || !strchr("01", tab[2])) return false;
    app->settings = (Settings){size, tab[0] == '1', tab[2] == '1'};
    return true;
}

/* 加载两类设置 */
bool settings_load(App *app)
{
    app->settings = (Settings){8, false, true};
    app->categories = (Categories){.order = {1, 2, 3}};
    return load_config(app, true) && load_config(app, false);
}
