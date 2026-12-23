#include "user.h"
#include "storage.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

/* 判断当前用户是否为管理员 */
bool is_admin(const App *app)
{
    return app->current && app->current->admin;
}

/* 检查当前用户能否投稿 */
bool can_submit(const App *app)
{
    return is_admin(app) || (app->current && app->current->can_submit);
}

/* 按账号名查找用户 */
static User *lookup(const App *app, const char *name)
{
    for (User *u = app->users; u; u = u->next)
        if (!strcmp(name, u->name)) return u;
    return NULL;
}

/* 用密码和盐值计算校验值 */
static bool derive(const User *u, const char *password, unsigned char *out)
{
    return PKCS5_PBKDF2_HMAC(password, -1, u->salt, sizeof u->salt,
                            600000, EVP_sha256(), sizeof u->verifier, out) == 1;
}

/* 核对密码并设置当前用户 */
bool login(App *app, const char *name, const char *password)
{
    unsigned char check[32];
    User *u = lookup(app, name);
    app->current = NULL;
    if (u && derive(u, password, check) &&
        CRYPTO_memcmp(check, u->verifier, sizeof check) == 0)
        app->current = u;
    OPENSSL_cleanse(check, sizeof check);
    return app->current != NULL;
}

/* 检查账号名是否可用 */
static bool valid_name(const char *name)
{
    size_t len = strlen(name);
    if (!len || len >= sizeof(((User *)0)->name)) return false;
    for (size_t i = 0; i < len; ++i)
        if ((unsigned char)name[i] <= 32 || name[i] == 127) return false;
    return true;
}

/* 保存用户信息 */
static bool write_users(FILE *out, const void *data)
{
    /* 盐值和校验值转成十六进制保存 */
    for (const User *u = data; u; u = u->next) {
        fprintf(out, "%d\t%s\t%d\t%d\t", u->id, u->name, u->admin, u->can_submit);
        for (size_t i = 0; i < sizeof u->salt; ++i) fprintf(out, "%02x", u->salt[i]);
        fputc('\t', out);
        for (size_t i = 0; i < sizeof u->verifier; ++i) fprintf(out, "%02x", u->verifier[i]);
        fputc('\n', out);
    }
    return !ferror(out);
}

/* 创建账号，首个账号为管理员 */
bool create_account(App *app, const char *name, const char *password)
{
    /* 第一个账号为管理员，其他账号由管理员创建 */
    if ((app->users && !is_admin(app)) || !valid_name(name) || lookup(app, name)
        || strlen(password) < 8 || strlen(password) > 127) return false;
    int max_id = 0;
    for (User *p = app->users; p; p = p->next)
        if (p->id > max_id) max_id = p->id;
    /* 新用户编号还要避开历史记录中的作者编号 */
    for (News *p = app->news.head; p; p = p->next)
        if (p->author_id > max_id) max_id = p->author_id;
    for (News *p = app->archive.head; p; p = p->next) {
        if (p->author_id > max_id) max_id = p->author_id;
        if (p->deleted_by > max_id) max_id = p->deleted_by;
    }
    for (Comment *c = app->comments; c; c = c->next)
        if (c->author_id > max_id) max_id = c->author_id;
    if (max_id == INT_MAX) return false;
    User *u = calloc(1, sizeof *u);
    if (!u) return false;
    u->id = max_id + 1;
    strcpy(u->name, name);
    u->admin = !app->users;
    u->next = app->users;
    if (RAND_bytes(u->salt, sizeof u->salt) != 1 || !derive(u, password, u->verifier)
        || !save_file("users.txt", write_users, u)) {
        free(u);
        return false;
    }
    app->users = u;
    return true;
}

/* 设置普通用户的投稿权限 */
bool set_permission(App *app, int id, bool allow)
{
    if (!is_admin(app)) return false;
    for (User *u = app->users; u; u = u->next) {
        if (u->id != id || u->admin) continue;
        bool old = u->can_submit;
        u->can_submit = allow;
        if (save_file("users.txt", write_users, app->users)) return true;
        u->can_submit = old;
        return false;
    }
    return false;
}

/* 退出登录并释放用户链表 */
void users_clear(App *app)
{
    app->current = NULL;
    while (app->users) {
        User *u = app->users;
        app->users = u->next;
        free(u);
    }
}

/* 解析一行用户记录 */
static bool parse_user(App *app, char *line)
{
    char *f[6] = {line};
    for (int i = 1; i < 6; ++i) {
        char *tab = strchr(f[i-1], '\t');
        if (!tab) return false;
        *tab = '\0';
        f[i] = tab + 1;
    }
    errno = 0;
    long id = strtol(f[0], NULL, 10);
    if (errno || id <= 0 || id > INT_MAX || strspn(f[0], "0123456789") != strlen(f[0])
        || !valid_name(f[1]) || lookup(app, f[1])
        || (strcmp(f[2], "0") && strcmp(f[2], "1"))
        || (strcmp(f[3], "0") && strcmp(f[3], "1"))
        || strlen(f[4]) != 32 || strlen(f[5]) != 64) return false;
    for (User *p = app->users; p; p = p->next)
        if (p->id == id) return false;
    User *u = calloc(1, sizeof *u);
    if (!u) return false;
    if (!OPENSSL_hexstr2buf_ex(u->salt, sizeof u->salt, NULL, f[4], 0)
        || !OPENSSL_hexstr2buf_ex(u->verifier, sizeof u->verifier, NULL, f[5], 0)) {
        free(u);
        return false;
    }
    u->id = (int)id;
    strcpy(u->name, f[1]);
    u->admin = *f[2] == '1';
    u->can_submit = *f[3] == '1';
    u->next = app->users;
    app->users = u;
    return true;
}

/* 读取并检查用户文件 */
bool users_load(App *app)
{
    FILE *in = fopen("users.txt", "rb");
    if (!in) return errno == ENOENT;
    int admins = 0;
    size_t row = 0;
    bool ok = true;
    char line[256];
    while (fgets(line, sizeof line, in)) {
        ++row;
        size_t len = strlen(line);
        if (!len || line[len-1] != '\n') { ok = false; break; }
        line[--len] = '\0';
        if (len && line[len-1] == '\r') line[len-1] = '\0';
        if (!parse_user(app, line)) { ok = false; break; }
        admins += app->users->admin;
    }
    if (ferror(in) || admins != 1) ok = false;
    if (fclose(in)) ok = false;
    if (!ok) {
        fprintf(stderr, "users.txt 加载失败，请检查第 %zu 行和管理员数量。\n", row);
        users_clear(app);
    }
    return ok;
}

/* 根据用户编号查找账号名 */
const char *account_name(const App *app, int id)
{
    for (const User *u = app->users; u; u = u->next)
        if (u->id == id) return u->name;
    return "历史账号";
}

/* 修改账号名或密码 */
bool update_account(App *app, int id, const char *name, const char *password)
{
    if (!is_admin(app) || (!*name && !*password)) return false;
    User *u = app->users;
    while (u && u->id != id) u = u->next;
    if (!u) return false;
    // 在副本上改名和换密码，检查通过后再写回
    User changed = *u;
    if (*name) {
        User *other = lookup(app, name);
        if (!valid_name(name) || (other && other != u)) return false;
        strcpy(changed.name, name);
    }
    if (*password && (strlen(password) < 8 || strlen(password) > 127 ||
        RAND_bytes(changed.salt, sizeof changed.salt) != 1 ||
        !derive(&changed, password, changed.verifier))) return false;
    User old = *u;
    *u = changed;
    if (save_file("users.txt", write_users, app->users)) return true;
    *u = old;
    return false;
}
