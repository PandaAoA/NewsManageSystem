#include "settings.h"
#include "storage.h"
#include <errno.h>
#include <string.h>

_Static_assert(CATEGORY_COUNT <= 9, "分类文件使用一位数字表示编号");

// 检查分类是否重复或全部停用
static bool valid_categories(Categories value)
{
    bool seen[CATEGORY_COUNT + 1] = {false};
    bool enabled = false;
    for (int i = 0; i < CATEGORY_COUNT; ++i) {
        int id = value.order[i];
        if (id < 1 || id > CATEGORY_COUNT || seen[id]) return false;
        seen[id] = true;
        if (!value.disabled[id]) enabled = true;
    }
    // 保留至少一个可投稿分类，防止录入流程无选项可选
    return enabled;
}

// 保存分类顺序和启用状态
static bool write_categories(FILE *out, const void *data)
{
    const Categories *c = data;
    for (int i = 0; i < CATEGORY_COUNT; ++i)
        if (fprintf(out, "%d", c->order[i]) < 0) return false;
    if (fputc('\t', out) == EOF) return false;
    for (int id = 1; id <= CATEGORY_COUNT; ++id)
        if (fprintf(out, "%d", c->disabled[id]) < 0) return false;
    return fputc('\n', out) != EOF;
}

// 保存分页和排序设置
static bool write_settings(FILE *out, const void *data)
{
    const Settings *s = data;
    return fprintf(out, "%d\t%d\t%d\n", s->page_size, s->by_author, s->descending) > 0;
}

// 检查并更新分类设置
bool set_categories(App *app, Categories value)
{
    if (!is_admin(app) || !valid_categories(value) ||
        !save_file("categories.txt", write_categories, &value)) return false;
    app->categories = value;
    return true;
}

// 检查并更新显示设置
bool set_settings(App *app, Settings value)
{
    if (!is_admin(app) || value.page_size < 1 || value.page_size > MAX_PAGE_SIZE ||
        !save_file("settings.txt", write_settings, &value)) return false;
    app->settings = value;
    return true;
}

// 读取分类或显示设置文件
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
        if (strlen(line) != CATEGORY_COUNT || strlen(tab) != CATEGORY_COUNT ||
            strspn(tab, "01") != CATEGORY_COUNT) return false;
        for (int i = 0; i < CATEGORY_COUNT; ++i) {
            app->categories.order[i] = line[i] - '0';
            app->categories.disabled[i+1] = tab[i] == '1';
        }
        return valid_categories(app->categories);
    }
    int size = number(line);
    if (size < 1 || size > MAX_PAGE_SIZE || strlen(tab) != 3 || tab[1] != '\t' ||
        !strchr("01", tab[0]) || !strchr("01", tab[2])) return false;
    app->settings = (Settings){size, tab[0] == '1', tab[2] == '1'};
    return true;
}

// 加载两类设置
bool settings_load(App *app)
{
    app->settings = (Settings){8, false, true};
    app->categories = (Categories){0};
    for (int i = 0; i < CATEGORY_COUNT; ++i) app->categories.order[i] = i + 1;
    return load_config(app, true) && load_config(app, false);
}
