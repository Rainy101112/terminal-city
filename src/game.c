#include "game.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define ARRAY_LEN(array) ((int)(sizeof(array) / sizeof((array)[0])))

static const char *const location_names[LOCATION_COUNT] = {
    [LOCATION_HOME] = "家",
    [LOCATION_STREET] = "街道",
    [LOCATION_WORK] = "工厂",
    [LOCATION_RESTAURANT] = "餐馆",
    [LOCATION_PARK] = "公园",
};

static const char initial_story[] =
    "清晨的光从狭窄的窗缝里漏进来，落在掉漆的墙纸上。你从吱呀作响的旧床上坐起，"
    "窗外已经传来轨道车的轰鸣。终端之城又醒了，你也必须醒来。今天，你打算怎样活下去？";

static const char faint_story[] =
    "一阵天旋地转，你眼前一黑，整个人朝地面倒了下去。不知过了多久，你在自家的旧床上醒来，"
    "浑身像被抽空了一样。窗外，终端之城的喧嚣依旧没有停歇。";

static const action_t home_actions[] = {
    {
        .name = "睡觉（睡到 07:00）",
        .hint = "恢复疲劳；睡足 6 小时还能恢复心情和健康",
        .story = "你关掉那盏忽明忽暗的灯，把自己扔到旧床上。疲倦像潮水一样漫上来，你很快沉入梦乡。"
                 "梦里没有账单，也没有工厂的汽笛声，只有一片久违的安静。等你再睁开眼，"
                 "窗外已经大亮，新的一天正等着你。",
        .minutes = 0, // 由 EFFECT_SLEEP 动态计算。
        .destination = -1,
        .window = WINDOW_SLEEP,
        .effect = EFFECT_SLEEP,
    },
    {
        .name = "小睡片刻（1 小时）",
        .hint = "疲劳 +15，心情 +2，饥饿 -3",
        .story = "你在那张旧沙发上蜷了一会儿。半梦半醒之间，走廊里的脚步声和管道的滴水声都变得很远。"
                 "虽然只有一个小时，但紧绷的神经总算松弛了一些。你揉了揉脸，重新坐起来，"
                 "感觉又能撑过今天了。",
        .minutes = 60,
        .mood_delta = 2,
        .hunger_delta = -3,
        .fatigue_delta = 15,
        .destination = -1,
    },
    {
        .name = "出门（前往街道）",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你推开门，走上终端之城的街道。霓虹招牌在潮湿的空气里闪烁，轨道车从头顶轰鸣而过。"
                 "行人匆匆来去，每个人都像在追赶什么，又像是什么都没追上。你拉了拉衣领，汇入人流。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t street_actions[] = {
    {
        .name = "前往工厂",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你沿着街道朝工厂区走去。路边的广告牌不断变换着颜色，空气里渐渐多了一股机油味。"
                 "远处的烟囱在灰蒙蒙的天空下吐着白雾，像一头头沉默的巨兽。你加快了脚步，不想迟到。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_WORK,
    },
    {
        .name = "前往餐馆",
        .hint = "步行 10 分钟：疲劳 -1，饥饿 -1",
        .story = "你拐进一条飘着食物香气的小巷。餐馆的招牌在油烟里泛着暖黄的光，"
                 "玻璃窗上蒙着一层水汽。透过窗户，能看见里面坐满了低头吃饭的人。"
                 "你的肚子不争气地叫了一声，于是摸了摸口袋，推门走了进去。",
        .minutes = 10,
        .hunger_delta = -1,
        .fatigue_delta = -1,
        .destination = LOCATION_RESTAURANT,
    },
    {
        .name = "前往公园",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你穿过车流，来到城市中央的公园。这里难得地安静，老树在风里轻轻摇晃，"
                 "长椅上散坐着几个发呆的人。远处的摩天楼高高立着，像一排沉默的牙齿。"
                 "你放慢脚步，深吸了一口带着草木味的空气。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_PARK,
    },
    {
        .name = "回家",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你拖着脚步往家的方向走。街灯一盏盏亮起来，把影子拉得很长。"
                 "熟悉的那栋旧楼出现在巷子尽头，窗口透出一点昏黄的光。"
                 "你加快了脚步，想着那张虽然破旧却属于自己的床。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_HOME,
    },
    {
        .name = "和路人闲聊（30 分钟）",
        .hint = "心情 +5，疲劳 -2，饥饿 -1",
        .story = "你坐在路边的长椅上，和同样正在休息、打发时间的路人闲聊了起来。"
                 "他聊到了他的工作，说班次越来越长，工钱却总也不见涨。你听着他絮絮叨叨，"
                 "忽然觉得他很辛苦，也觉得这座城里的每个人都活得很辛苦。",
        .minutes = 30,
        .mood_delta = 5,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = -1,
    },
};

static const action_t work_actions[] = {
    {
        .name = "上白班（4 小时，日结 ¥120）",
        .hint = "08:00–14:00 开工：疲劳 -30，饥饿 -20，心情 -5",
        .story = "流水线在面前不知疲倦地转动，你熟练地重复着同一个动作。车间里很吵，"
                 "机油和金属粉尘的味道呛得人嗓子发干。四个小时过去，你的肩膀又酸又沉，"
                 "腿也有些发麻，但想到今天的工钱，还是咬牙撑了下来。",
        .minutes = 240,
        .mood_delta = -5,
        .hunger_delta = -20,
        .fatigue_delta = -30,
        .wage = 120,
        .destination = -1,
        .window = WINDOW_WORK,
    },
    {
        .name = "加班（3 小时，日结 ¥80）",
        .hint = "18:00–20:00 开工：疲劳 -35，饥饿 -15，心情 -8，健康 -2",
        .story = "夜班的车间里只剩下机器和疲惫的呼吸声。惨白的灯光下，你的眼皮越来越沉，"
                 "手指却不敢停下来。三个小时像被拉长了一百年。等你走出厂门，"
                 "整条街已经没什么人了，只有冷风迎面吹来。",
        .minutes = 180,
        .health_delta = -2,
        .mood_delta = -8,
        .hunger_delta = -15,
        .fatigue_delta = -35,
        .wage = 80,
        .destination = -1,
        .window = WINDOW_OVERTIME,
    },
    {
        .name = "回街道",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你摘下工牌，走出工厂大门。外面的空气一下子涌进来，带着夜色和潮气。"
                 "街道上还有零星的车灯，远处传来便利店的关门声。你活动了一下僵硬的脖子，慢慢往回走。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t restaurant_actions[] = {
    {
        .name = "吃顿正餐（30 分钟，¥35）",
        .hint = "饥饿 +55，心情 +5，健康 +3",
        .story = "热气腾腾的饭菜端了上来，你顾不上烫，先扒了两大口。"
                 "廉价蛋白和合成蔬菜的味道算不上多好，但胃里终于有了着落。"
                 "嘈杂的小店里，每个人都在埋头对付自己面前的食物。"
                 "你放慢速度，把最后一点汤汁也喝干净了。",
        .minutes = 30,
        .health_delta = 3,
        .mood_delta = 5,
        .hunger_delta = 55,
        .cost = 35,
        .destination = -1,
        .hunger_limit = PLAYER_STAT_MAX,
    },
    {
        .name = "吃份简餐（15 分钟，¥12）",
        .hint = "饥饿 +25，心情 +1",
        .story = "你要了一份最便宜的简餐，站在柜台边匆匆吃完。味道很淡，分量也不多，"
                 "但比饿着肚子强。窗外的行人来来往往，你咽下最后一口，擦了擦嘴，"
                 "觉得自己又活过来了一点。",
        .minutes = 15,
        .mood_delta = 1,
        .hunger_delta = 25,
        .cost = 12,
        .destination = -1,
        .hunger_limit = PLAYER_STAT_MAX,
    },
    {
        .name = "回街道",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你走出餐馆，身后传来厨房的锅铲声和老板的吆喝。街道上的风吹过来，"
                 "带着一点油烟和雨水的味道。霓虹灯在积水里碎成一片一片，你辨了辨方向，朝街口走去。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t park_actions[] = {
    {
        .name = "散步（1 小时）",
        .hint = "心情 +12，疲劳 -8，饥饿 -4，健康 +2",
        .story = "你沿着公园的小路慢慢走。风从树梢间漏下来，吹散了身上的疲惫。"
                 "长椅上有老人在喂鸟，远处的孩子在追逐打闹。你忽然发现，"
                 "自己已经很久没有这样抬头看过天空了。路还很长，但你暂时不想去想。",
        .minutes = 60,
        .health_delta = 2,
        .mood_delta = 12,
        .hunger_delta = -4,
        .fatigue_delta = -8,
        .destination = -1,
    },
    {
        .name = "坐在长椅上休息（30 分钟）",
        .hint = "疲劳 +12，心情 +5，饥饿 -2",
        .story = "你在长椅上坐下来，看着天边的云一点点变暗。风很轻，树叶沙沙作响。"
                 "你什么都没想，只是让自己安安静静地待了一会儿。"
                 "远处传来隐约的钟声，提醒你时间还在往前走。",
        .minutes = 30,
        .mood_delta = 5,
        .hunger_delta = -2,
        .fatigue_delta = 12,
        .destination = -1,
    },
    {
        .name = "回街道",
        .hint = "步行 15 分钟：疲劳 -2，饥饿 -1",
        .story = "你从长椅上起身，拍了拍衣服，沿着来时的路走回街道。公园里的鸟鸣渐渐远了，"
                 "车流声重新包围过来。城市像一台永不休息的机器，而你又回到了它的齿轮之间。",
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static void game_add_message(game_t *game, const char *text) {
    if (game->message_count == GAME_MESSAGE_LOG) {
        memmove(game->messages[0], game->messages[1],
                (size_t)(GAME_MESSAGE_LOG - 1) * GAME_MESSAGE_MAX);
        game->message_count--;
    }
    snprintf(game->messages[game->message_count], GAME_MESSAGE_MAX, "%s", text);
    game->message_count++;
}

static void append_text(char *buf, size_t size, size_t *used, const char *format, ...) {
    if (*used + 1 >= size) {
        return;
    }
    va_list args;
    va_start(args, format);
    int written = vsnprintf(buf + *used, size - *used, format, args);
    va_end(args);
    if (written > 0) {
        *used += (size_t)written;
        if (*used >= size) {
            *used = size - 1;
        }
    }
}

static void format_changes(char *out, size_t out_size,
                           const player_t *before, const player_t *after) {
    char buf[GAME_MESSAGE_MAX];
    size_t used = 0;
    buf[0] = '\0';

    const struct {
        const char *label;
        int delta;
    } stats[] = {
        {"健康", after->health - before->health},
        {"心情", after->mood - before->mood},
        {"饥饿", after->hunger - before->hunger},
        {"疲劳", after->fatigue - before->fatigue},
    };

    for (size_t i = 0; i < sizeof(stats) / sizeof(stats[0]); i++) {
        if (stats[i].delta == 0) {
            continue;
        }
        append_text(buf, sizeof(buf), &used, "%s%s %+d",
                    used > 0 ? "，" : "", stats[i].label, stats[i].delta);
    }

    int money_delta = after->money - before->money;
    if (money_delta != 0) {
        append_text(buf, sizeof(buf), &used, "%s金钱 %+d",
                    used > 0 ? "，" : "", money_delta);
    }
    snprintf(out, out_size, "%s", buf);
}

static void game_announce_action(game_t *game, const action_t *action,
                                 const player_t *before, int minutes) {
    char head[192];
    if (action->effect == EFFECT_SLEEP) {
        int hours = minutes / 60;
        int minute_part = minutes % 60;
        if (hours > 0 && minute_part > 0) {
            snprintf(head, sizeof(head), "你睡了 %d 小时 %d 分钟，在 07:00 醒来",
                     hours, minute_part);
        } else if (hours > 0) {
            snprintf(head, sizeof(head), "你睡了 %d 小时，在 07:00 醒来", hours);
        } else {
            snprintf(head, sizeof(head), "你睡了 %d 分钟，在 07:00 醒来", minute_part);
        }
    } else if (action->destination >= 0) {
        snprintf(head, sizeof(head), "你来到了%s",
                 game_location_name((location_t)action->destination));
    } else {
        // 结果消息里只写行动名，省略“（耗时/价格）”这类菜单说明，避免消息过长。
        const char *open = strstr(action->name, "（");
        int name_length = open != NULL ? (int)(open - action->name)
                                       : (int)strlen(action->name);
        snprintf(head, sizeof(head), "完成「%.*s」", name_length, action->name);
    }

    char changes[GAME_MESSAGE_MAX];
    format_changes(changes, sizeof(changes), before, &game->player);

    char message[GAME_MESSAGE_MAX];
    size_t used = 0;
    message[0] = '\0';
    append_text(message, sizeof(message), &used, "%s", head);
    if (changes[0] != '\0') {
        append_text(message, sizeof(message), &used, "：%s。", changes);
    } else {
        append_text(message, sizeof(message), &used, "。");
    }
    game_add_message(game, message);
}

const char *game_location_name(location_t location) {
    if ((unsigned)location >= (unsigned)LOCATION_COUNT) {
        return "未知";
    }
    return location_names[location];
}

void game_init(game_t *game) {
    if (game == NULL) {
        return;
    }
    memset(game, 0, sizeof(*game));
    player_init(&game->player);
    game->day = 1;
    game->minute = 8 * 60;
    game->location = LOCATION_HOME;
    game->game_over = false;
    game_add_message(game, "第 1 天，08:00。你在终端之城的小屋里醒来。");
    snprintf(game->story, sizeof(game->story), "%s", initial_story);
}

const action_t *game_actions(const game_t *game, int *count) {
    const action_t *actions = NULL;
    int n = 0;
    if (game == NULL) {
        if (count != NULL) {
            *count = 0;
        }
        return NULL;
    }
    switch (game->location) {
    case LOCATION_HOME:
        actions = home_actions;
        n = ARRAY_LEN(home_actions);
        break;
    case LOCATION_STREET:
        actions = street_actions;
        n = ARRAY_LEN(street_actions);
        break;
    case LOCATION_WORK:
        actions = work_actions;
        n = ARRAY_LEN(work_actions);
        break;
    case LOCATION_RESTAURANT:
        actions = restaurant_actions;
        n = ARRAY_LEN(restaurant_actions);
        break;
    case LOCATION_PARK:
        actions = park_actions;
        n = ARRAY_LEN(park_actions);
        break;
    default:
        break;
    }
    if (count != NULL) {
        *count = n;
    }
    return actions;
}

static bool window_allows(window_t window, int minute) {
    switch (window) {
    case WINDOW_ANY:
        return true;
    case WINDOW_SLEEP:
        return minute >= 20 * 60 || minute < 7 * 60;
    case WINDOW_WORK:
        return minute >= 8 * 60 && minute <= 14 * 60;
    case WINDOW_OVERTIME:
        return minute >= 18 * 60 && minute <= 20 * 60;
    }
    return false;
}

static const char *window_reason(window_t window) {
    switch (window) {
    case WINDOW_SLEEP:
        return "只能在 20:00 到次日 07:00 之间睡觉";
    case WINDOW_WORK:
        return "白班只能在 08:00 到 14:00 之间开工";
    case WINDOW_OVERTIME:
        return "加班只能在 18:00 到 20:00 之间开工";
    case WINDOW_ANY:
    default:
        return "";
    }
}

static void set_reason(char *reason, size_t reason_size, const char *text) {
    if (reason != NULL && reason_size > 0) {
        snprintf(reason, reason_size, "%s", text);
    }
}

bool game_action_available(const game_t *game, const action_t *action,
                           char *reason, size_t reason_size) {
    if (reason != NULL && reason_size > 0) {
        reason[0] = '\0';
    }
    if (game == NULL || action == NULL) {
        return false;
    }
    if (game->game_over) {
        set_reason(reason, reason_size, "你已经倒下了");
        return false;
    }
    if (!window_allows(action->window, game->minute)) {
        set_reason(reason, reason_size, window_reason(action->window));
        return false;
    }
    if (action->cost > game->player.money) {
        if (reason != NULL && reason_size > 0) {
            snprintf(reason, reason_size, "钱不够（需要 ¥%d）", action->cost);
        }
        return false;
    }
    if (action->hunger_limit > 0 && game->player.hunger >= action->hunger_limit) {
        set_reason(reason, reason_size, "你现在不饿");
        return false;
    }
    return true;
}

static void game_advance_time(game_t *game, int minutes) {
    if (minutes <= 0) {
        return;
    }
    int total = game->minute + minutes;
    game->day += total / (24 * 60);
    game->minute = total % (24 * 60);
}

// 距离下一个 07:00 还有多少分钟。调用前已由 WINDOW_SLEEP 保证不是 07:00 整。
static int sleep_minutes(const game_t *game) {
    const int wake = 7 * 60;
    if (game->minute < wake) {
        return wake - game->minute;
    }
    return 24 * 60 - game->minute + wake;
}

static void game_finish_or_die(game_t *game) {
    if (game->player.hunger <= 0) {
        game->player.health -= 5;
        player_clamp(&game->player);
        game_add_message(game, "饥饿正在损害你的健康（健康 -5）。");
    }
    if (player_is_dead(&game->player)) {
        game->game_over = true;
        game_add_message(game, "你倒下了……");
    }
}

static void game_faint(game_t *game) {
    game_advance_time(game, 6 * 60);
    game->location = LOCATION_HOME;
    game->player.health -= 10;
    game->player.mood -= 10;
    game->player.hunger -= 10;
    game->player.fatigue = 30;
    player_clamp(&game->player);
    snprintf(game->story, sizeof(game->story), "%s", faint_story);

    char message[GAME_MESSAGE_MAX];
    snprintf(message, sizeof(message),
             "你因疲劳过度昏了过去，6 小时后在家中醒来（第 %d 天 %02d:%02d）。",
             game->day, game->minute / 60, game->minute % 60);
    game_add_message(game, message);
    game_finish_or_die(game);
}

void game_perform_action(game_t *game, const action_t *action) {
    if (game == NULL || action == NULL || game->game_over) {
        return;
    }
    char reason[160];
    if (!game_action_available(game, action, reason, sizeof(reason))) {
        return;
    }
    if (game->player.fatigue <= 0) {
        game_faint(game);
        return;
    }

    player_t before = game->player;

    int minutes = action->minutes;
    if (action->effect == EFFECT_SLEEP) {
        minutes = sleep_minutes(game);
    }

    int percent = 100;
    if (action->wage > 0) {
        if (game->player.fatigue < 30) {
            percent /= 2;
        }
        if (game->player.mood == 0) {
            percent /= 2;
        }
    }
    int wage = action->wage * percent / 100;

    int mood_before = game->player.mood;
    int mood_gain = 0;

    if (action->effect == EFFECT_SLEEP) {
        // 每睡 1 小时：疲劳 +15，饥饿 -4；睡足 6 小时额外恢复健康与心情。
        game->player.fatigue += minutes * 15 / 60;
        game->player.hunger -= minutes * 4 / 60;
        if (minutes >= 6 * 60) {
            game->player.health += 5;
            mood_gain = 5;
        }
    } else {
        game->player.health += action->health_delta;
        game->player.hunger += action->hunger_delta;
        game->player.fatigue += action->fatigue_delta;
        mood_gain = action->mood_delta;
    }

    bool mood_halved = mood_before == 0 && mood_gain > 0;
    if (mood_halved) {
        mood_gain = (mood_gain + 1) / 2;
    }
    game->player.mood += mood_gain;

    game->player.money += wage - action->cost;
    game_advance_time(game, minutes);
    if (action->destination >= 0) {
        game->location = (location_t)action->destination;
    }
    player_clamp(&game->player);

    if (percent < 100) {
        char note[128];
        snprintf(note, sizeof(note), "状态不佳：本次收入只有平时的 %d%%。", percent);
        game_add_message(game, note);
    }
    if (mood_halved) {
        game_add_message(game, "心情糟透了，正面情绪收益减半。");
    }
    game_announce_action(game, action, &before, minutes);
    if (action->story != NULL) {
        snprintf(game->story, sizeof(game->story), "%s", action->story);
    }
    game_finish_or_die(game);
}
