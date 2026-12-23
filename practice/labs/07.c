#include "lab.h"


/* 先看热度如何变化，再设置置顶，最后导入一张本地图片 */
bool lab7(App *app, bool alt)
{
    if (!login(app, "user01", "CampusDemo1")) return false;
    printf("阅读前 %zu\n", score(app, 15));
    if (!record_read(app, 15) || !toggle_star(app, 15)) return false;
    printf("阅读并收藏后 %zu\n", score(app, 15));

    if (alt) CHECK(toggle_star(app, 15));
    printf("最终收藏 %d，热度 %zu\n", starred(app, 15), score(app, 15));
    CHECK(starred(app, 15) == !alt);
    if (!login(app, "admin", "CampusDemo1")) return false;
    CHECK(set_pin(app, 15, ""));
    printf("长期置顶 %d\n", pinned(app, 15));
    if (!attach_image(app, 30, "photo.png")) return false;
    puts("已保存 images/30.png");
    return true;
}
