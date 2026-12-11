#pragma once

#include "core/types.hpp"
#include "core/input.hpp"
#include <cstdint>

namespace dino {

// Centralized zero-allocation bilingual string table (UTF-8).
// Default language is Simplified Chinese (LANG_ZH); press F2 or use menus to switch to English (LANG_EN).
enum TextId : uint16_t {
    T_WINDOW_TITLE = 0,
    T_GAME_TITLE,
    T_GAME_SUBTITLE,
    T_MENU_PLAY,
    T_MENU_GUIDE,
    T_MENU_KEYS,
    T_MENU_LANG,
    T_MENU_DISPLAY,
    T_MENU_EXIT,
    T_TITLE_HINT_1,
    T_TITLE_HINT_2,

    T_DISP_1080_WIN,
    T_DISP_1080_FULL,
    T_DISP_1080_EXCL,
    T_DISP_720_WIN,

    // Role select
    T_ROLE_SELECT_HEADER,
    T_ROLE_START_TAG,
    T_ROLE_SELECT_HINT,
    T_ROLE_NAME_0,
    T_ROLE_NAME_1,
    T_ROLE_NAME_2,
    T_ROLE_TAG_0,
    T_ROLE_TAG_1,
    T_ROLE_TAG_2,

    // 6 Level names
    T_LVL_NAME_0,
    T_LVL_NAME_1,
    T_LVL_NAME_2,
    T_LVL_NAME_3,
    T_LVL_NAME_4,
    T_LVL_NAME_5,

    // Role & Mechanics Guide Screen (Items 7 & 12)
    T_GUIDE_HEADER_P1,
    T_GUIDE_HEADER_P2,
    T_GUIDE_FOOTER,
    T_GUIDE_R0_DESC1,
    T_GUIDE_R0_DESC2,
    T_GUIDE_R0_DESC3,
    T_GUIDE_R0_STATS,
    T_GUIDE_R1_DESC1,
    T_GUIDE_R1_DESC2,
    T_GUIDE_R1_DESC3,
    T_GUIDE_R1_STATS,
    T_GUIDE_R2_DESC1,
    T_GUIDE_R2_DESC2,
    T_GUIDE_R2_DESC3,
    T_GUIDE_R2_STATS,
    T_GUIDE_MECH_TITLE1,
    T_GUIDE_MECH_BODY1,
    T_GUIDE_MECH_TITLE2,
    T_GUIDE_MECH_BODY2,
    T_GUIDE_MECH_TITLE3,
    T_GUIDE_MECH_BODY3,
    T_GUIDE_MECH_TITLE4,
    T_GUIDE_MECH_BODY4,

    // Pause menu
    T_PAUSE_TITLE,
    T_PAUSE_RESUME,
    T_PAUSE_RESTART,
    T_PAUSE_GUIDE,
    T_PAUSE_KEYS,
    T_PAUSE_LANG,
    T_PAUSE_DISPLAY,
    T_PAUSE_LEVEL_SEL,
    T_PAUSE_TITLE_SCR,

    // Key remap
    T_REMAP_TITLE,
    T_REMAP_PRESS_KEY,
    T_REMAP_RESET,
    T_REMAP_BACK,
    T_ACT_0, T_ACT_1, T_ACT_2, T_ACT_3, T_ACT_4,
    T_ACT_5, T_ACT_6, T_ACT_7, T_ACT_8, T_ACT_9,

    // Level Clear
    T_CLEAR_TITLE,
    T_CLEAR_SECRET_TITLE,
    T_CLEAR_BOSS_TITLE,
    T_CLEAR_NEXT,
    T_CLEAR_REPLAY,
    T_CLEAR_SELECT,

    // HUD & Dynamic Banners
    T_HUD_FIRE_OK,
    T_HUD_CD_FMT,
    T_HUD_GEM_FMT,
    T_HUD_BOSS,
    T_HUD_BOOST,
    T_HUD_O2,
    T_BANNER_COOLDOWN_FMT,
    T_BANNER_DELAY_FMT,
    T_BANNER_CHECKPOINT,
    T_BANNER_SHOWCASE,
    T_BANNER_GOT_WEAPON,
    T_BANNER_VALVE_OPEN,
    T_BANNER_VALVE_CLOSE,
    T_BANNER_PUZZLE_SOLVED,
    T_BANNER_SEQ_WRONG,
    T_BANNER_CRYSTAL_HIT,
    T_BANNER_TOGGLE_A,
    T_BANNER_TOGGLE_B,
    T_BANNER_DELAY_STARTED,
    T_BANNER_DELAY_OPENED,
    T_BANNER_WATER_RESET,
    T_BANNER_AUTO_ANTIGRAV,
    T_BANNER_BOSS_INTRO,
    T_BANNER_BOSS_PHASE2,
    T_BANNER_BOSS_PHASE3,
    T_BANNER_SAVE_ERR,
    T_BANNER_SAVE_MIGRATED,
    T_BANNER_SAVE_CORRUPT,
    T_BANNER_LEVEL_ERR,
    T_BANNER_SECRET_FOUND,
    T_BANNER_CHASE_START,
    T_BANNER_VEHICLE_RIDE,
    T_BANNER_SWAP_COOLDOWN,
    T_BANNER_SWAP_MIDAIR,
    T_BANNER_SWAP_WATER,
    T_BANNER_SWAP_INVERTED,

    // Puzzle Clue Wall Boards (Item 4: dynamically fitted!)
    T_CLUE_SEQ_TITLE,
    T_CLUE_SEQ_HINT,
    T_CLUE_3SAT_TITLE,
    T_CLUE_SUBSET_TITLE,
    T_CLUE_SUBSET_HINT,
    T_CLUE_OPEN,
    T_CLUE_LOCK,

    // Error Dialogs (Item 11)
    T_ERR_INIT_TITLE,
    T_ERR_INIT_MSG,
    T_ERR_LEVEL_TITLE,
    T_ERR_LEVEL_MSG,
    T_ERR_SAVE_TITLE,
    T_ERR_SAVE_MSG,

    // In-World Tutorial Signposts (Item 7, indexed 0..9!)
    T_SIGN_TITLE,
    T_SIGN_0, // Level 1 start: move, variable jump, coyote, stomp combo, 1/2/3 swap
    T_SIGN_1, // Level 1 weapon '?' + F fire + 1.0s cooldown + shoot Q crystal
    T_SIGN_2, // Level 1 elevated aqueduct + Diver swim/Hydro-Boost + upper secret route
    T_SIGN_3, // Level 1 observation sequence rule (check wall W, hit b->c->a)
    T_SIGN_4, // Level 2 underwater puzzle + water-reset warning + flood valve -> raft rises
    T_SIGN_5, // Level 3 pre-set inverted gravity + anytime flip E + reversed spike floors V/A
    T_SIGN_6, // Level 3 3-second delayed pressure pad '@' + conservation toggle K
    T_SIGN_7, // Level 4 3-SAT circuit lock rule + minecart vehicle M
    T_SIGN_8, // Level 5 Subset-Sum {2,4,5,7,9}=13 rule + chase corridor warning!
    T_SIGN_9, // Level 6 Boss Arena: hit '?' for fireballs, stomp on green crown, watch phase shifts!

    T_COUNT
};

struct BilingualEntry {
    const char* zh;
    const char* en;
};

constexpr BilingualEntry kTexts[T_COUNT] = {
    // Window & Title
    { "小恐龙大冒险 - 三角色解谜与马尔可夫AI首领 (1080P 60FPS)", "DINO ADVENTURE - 3-ROLE PUZZLE & MARKOV BOSS (1080P 60FPS)" },
    { "小恐龙大冒险", "DINO ADVENTURE" },
    { "5大解谜关卡 + 隐藏路线/载具/追逐 + 8招AI首领战", "5 PUZZLE STAGES + SECRETS/VEHICLES/CHASE + 8-MOVE AI BOSS" },
    { "开始冒险 (5关卡 + 首领战)", "PLAY (5 LEVELS + BOSS)" },
    { "角色能力与玩法说明", "HERO & PUZZLE GUIDE" },
    { "自定义按键设置", "KEY CONFIG (REMAP)" },
    { "界面语言：简体中文 (按回车/F2切换)", "LANGUAGE: ENGLISH (ENTER/F2 TO SWITCH)" },
    { "清晰度设置", "DISPLAY MODE" },
    { "退出游戏", "EXIT GAME" },
    { "WASD/方向键移动  空格跳跃  Shift加速/水下冲刺  E反转重力  F发射火球", "WASD:MOVE  SPACE:JUMP  SHIFT:RUN/HYDRO-BOOST  E:FLIP  F:FIRE" },
    { "1/2/3或Q随时切恐龙  F2中英切换  F11全屏1080P  F1调试  M静音  ESC暂停", "1/2/3 OR Q:SWAP DINO  F2:ZH/EN  F11:1080P FULL  F1:DEBUG  ESC:PAUSE" },

    // Display modes
    { "1080P 清晰窗口 (F11切换全屏)", "1080P CRISP WINDOW (F11 FULL)" },
    { "1080P 无边框全屏 (F11切回窗口)", "1080P BORDERLESS FULLSCREEN" },
    { "1080P 独占全屏 60Hz (真独占)", "1080P EXCLUSIVE FULLSCREEN 60HZ" },
    { "720P 紧凑窗口 (低配节能)", "720P COMPACT WINDOW" },

    // Role select
    { "选择首发恐龙（游戏中可按 1/2/3 或 Q 随时切换）与关卡", "CHOOSE START DINO (SWAP ANYTIME: 1/2/3 OR Q) & STAGE" },
    { "【当前首发】", "[START DINO]" },
    { "左右选角色  上下选关卡  回车开始  H查看角色说明  F2切语言  ESC返回", "LEFT/RIGHT:DINO  UP/DOWN:STAGE  ENTER:START  H:GUIDE  F2:LANG" },
    { "经典恐龙", "REX-CLASSIC" },
    { "潜水恐龙", "AQUA-DIVER" },
    { "反重力恐龙", "ASTRO-GRAV" },
    { "高跳 + 顶碎砖块", "HIGH JUMP + BONK" },
    { "水下呼吸 + 极速冲刺", "SWIM + HYDRO-BOOST" },
    { "随时反转重力 + 踩反刺", "ANYTIME FLIP + SPIKE WALK" },

    // Level names
    { "第1关：青翠草甸（教学与顺序符文）", "1. GREEN MEADOW (INTRO & SEQ)" },
    { "第2关：潮汐水殿（水下谜题与气垫艇）", "2. AQUA SANCTUARY (FLOOD & SKIFF)" },
    { "第3关：倒置圣城（反重力与延迟门）", "3. INVERTED CITADEL (FLIP & DELAY)" },
    { "第4关：逻辑矿井（3-SAT电路与矿车）", "4. LOGIC MINES (3-SAT & CART)" },
    { "第5关：巅峰要塞（子集和与追逐战）", "5. GRAND CITADEL (SUM & CHASE)" },
    { "第6关：霸王龙首领竞技场（3阶段AI）", "6. OVERLORD BOSS ARENA (3-PHASE)" },

    // Role & Mechanics Guide Screen (Items 7 & 12)
    { "角色能力图鉴（第 1/2 页：按左右键查看操作与谜题规则）", "HERO ABILITY GUIDE (PAGE 1/2 - LEFT/RIGHT FOR RULES)" },
    { "操作手感与谜题规则（第 2/2 页：按左右键返回角色图鉴）", "CONTROLS & PUZZLE RULES (PAGE 2/2 - LEFT/RIGHT FOR HEROES)" },
    { "左右键翻页   F2 切换中/英文   ESC/回车 返回", "LEFT/RIGHT: SWITCH PAGE   F2: ZH/EN   ESC/ENTER: BACK" },
    { "定位：全能陆地跳跃与破墙主力", "ROLE: AGILE LAND JUMPER & BREAKER" },
    { "技能：最高跳跃与冲刺，头顶可撞碎红砖", "SKILL: HIGHEST JUMP/RUN, SMASHES BRICKS" },
    { "弱点：不可入水（落水会立即重置回存档点）", "LIMIT: WATER RESETS TO CHECKPOINT" },
    { "移速 190 | 跳速 360 | 氧气 无 | 破砖 有", "RUN 190 | JUMP 360 | SWIM NO | BONK YES" },
    { "定位：水下探索、水道解谜与水下冲刺专家", "ROLE: AQUATIC EXPLORER & HYDRO-SPRINTER" },
    { "技能：60秒氧气、穿越水栅(=)、Shift水下加速", "SKILL: 60S O2, SWIM GRATES(=), HYDRO-BOOST" },
    { "提示：触碰水中气泡(O)可瞬间补满氧气", "TIP: TOUCH BUBBLES(O) TO REFILL O2" },
    { "陆速 152 | 水冲 148 | 氧气 60秒 | 过栅 有", "RUN 152 | BOOST 148 | O2 60S | GRATE YES" },
    { "定位：空间翻转与天花板行进专家", "ROLE: GRAVITY MASTER & CEILING WALKER" },
    { "技能：按 E 随时(含空中)反转重力，0.25秒冷却", "SKILL: PRESS [E] TO FLIP ANYTIME (0.25S CD)" },
    { "技巧：尖刺背面可站立！正立踩V，倒立踩A", "TIP: WALK SPIKE BACKS (V UPRIGHT, A INVERT)" },
    { "移速 160 | 跳速 345 | 反转 随时 | 水下 无", "RUN 160 | JUMP 345 | FLIP ANYTIME | SWIM NO" },
    { "【1. 跳跃手感、连踩与武器】", "[1. JUMP FEEL, STOMP COMBO & FIREBALL]" },
    { "轻点低跳、长按高跳；支持土狼时间与预输入。空中连踩敌人高度递增！顶 ? 砖获得火球(F发射，冷却1秒)。",
      "Tap for low hop, hold for high jump; coyote time & jump buffer active. Chain enemy stomps for higher bounce! Hit '?' for fireball ([F], 1.0s CD)." },
    { "【2. 顺序符文 / 3-SAT / 子集和谜题】", "[2. SEQUENCE / 3-SAT / SUBSET-SUM PUZZLES]" },
    { "第1关看墙牌按顺序撞符文；第4关3-SAT让4个绿色条件全亮(X1=1,X2=0,X3=1)；第5关选砝码使总和正好=13(如4+9或2+4+7)。",
      "Lv1: Hit runes in wall order. Lv4 3-SAT: Light all 4 green clauses (X1=1,X2=0,X3=1). Lv5 Subset-Sum: Pick weights summing to 13 (4+9 or 2+4+7)." },
    { "【3. 载具、隐藏路线与多机关联动】", "[3. VEHICLES, SECRET EXITS & CHAINS]" },
    { "每关上方藏有高层宝石路线或紫色隐藏出口！站在矿车/气垫艇上自动前进；打开水阀(v)放水可升起浮台(R)。",
      "Every stage hides upper gem routes or purple secret exits! Stand on carts/skiffs to ride; valves(v) flood basins and lift buoyant rafts(R)." },
    { "【4. 马尔可夫AI首领（3阶段地形变化）】", "[4. MARKOV AI BOSS (3 TERRAIN PHASES)]" },
    { "首领学习你的习惯并拥有8种招式(含水下深水雷、召唤小怪、能量封路)。血量降到66%/33%会改变地形，趁头冠变绿踩击或火球输出！",
      "Boss adapts via Markov AI with 8 moves (depth mines, summons, lane barriers). Terrain shifts at 66%/33% HP; stomp green recovery crown or shoot!" },

    // Pause menu
    { "游戏已暂停", "PAUSED" },
    { "继续游戏", "RESUME GAME" },
    { "重新开始本关", "RESTART LEVEL" },
    { "角色能力与玩法说明", "HERO & PUZZLE GUIDE" },
    { "自定义按键设置", "KEY CONFIG (REMAP)" },
    { "切换语言：中文 / EN", "LANGUAGE: EN / 中文" },
    { "切换清晰度 (F11全屏)", "DISPLAY MODE (F11)" },
    { "返回选关界面", "LEVEL SELECT" },
    { "返回主菜单", "RETURN TO TITLE" },

    // Key remap
    { "实时按键设置（立即生效，无需重启）", "RUNTIME KEY REMAPPING (NO RESTART)" },
    { "【请按下新按键...】", "[PRESS ANY KEY...]" },
    { "恢复默认按键", "RESET DEFAULTS" },
    { "返回上级菜单", "BACK" },
    { "向左移动", "MOVE LEFT" },
    { "向右移动", "MOVE RIGHT" },
    { "向上看", "LOOK UP" },
    { "下蹲 / 下潜", "CROUCH / DIVE" },
    { "跳跃 / 上浮", "JUMP / SWIM" },
    { "冲刺 / 水下加速", "RUN / HYDRO-BOOST" },
    { "反转重力", "GRAVITY FLIP" },
    { "发射火球武器", "SHOOT WEAPON" },
    { "切换恐龙角色", "SWITCH DINO" },
    { "暂停菜单", "PAUSE" },

    // Level Clear
    { "关卡通过！", "LEVEL CLEAR!" },
    { "隐藏出口完美通关！", "SECRET EXIT CLEAR!" },
    { "霸王龙首领已击败！", "BOSS DEFEATED!" },
    { "进入下一关", "NEXT LEVEL" },
    { "重玩本关", "REPLAY LEVEL" },
    { "返回选关", "LEVEL SELECT" },

    // HUD & Dynamic Banners
    { "[F]火球:就绪", "[F]FIRE:OK" },
    { "冷却:%.1f秒", "CD:%.1fS" },
    { "宝石:%d/%d", "GEM:%d/%d" },
    { "首领", "BOSS" },
    { "冲刺!", "BOOST!" },
    { "氧气", "O2" },
    { "攻击冷却中！请等待 %.1f 秒", "ATTACK ON COOLDOWN! (%.1fS)" },
    { "延迟机关倒计时：%.1f 秒", "DELAY GATE IN: %.1fS!" },
    { "已抵达存档点！生命值已回满", "CHECKPOINT SAVED! HP RESTORED" },
    { "能力展示区：多路线可自由探索！", "ABILITY SHOWCASE ZONE!" },
    { "获得火球武器！按 [F] 发射（冷却1秒）", "GOT FIRE WEAPON! PRESS [F] TO SHOOT (1S CD)" },
    { "水阀已开启：水池蓄水，浮台正在上升！", "VALVE OPEN: BASIN FLOODED! RAFTS RISING!" },
    { "水阀已关闭：水池排空！", "VALVE CLOSED: BASIN DRAINED!" },
    { "谜题已解开！机关大门已开启！", "PUZZLE SOLVED! VAULT GATE OPENED!" },
    { "顺序错误，符文已重置！请查看墙面线索", "WRONG ORDER! RESET - CHECK CLUE WALL" },
    { "水晶触发！水流方向已反转", "CRYSTAL HIT! WATER CURRENTS REVERSED!" },
    { "守恒开关：A门开启 / B门关闭", "TOGGLE: GATE A OPEN / GATE B CLOSED" },
    { "守恒开关：B门开启 / A门关闭", "TOGGLE: GATE B OPEN / GATE A CLOSED" },
    { "延迟踏板已激活！3.0秒后开启大门", "DELAY PAD ACTIVATED! 3.0S COUNTDOWN!" },
    { "延迟大门已开启！", "DELAYED GATE OPENED!" },
    { "落水重置！请按 [2] 切换潜水恐龙入水", "WATER HAZARD! PRESS [2] FOR AQUA-DIVER!" },
    { "本关初始为倒置重力，已自动切换为 [3]反重力恐龙（按E反转）", "INVERTED START: AUTO-SWITCHED TO [3]ASTRO-GRAV ([E] TO FLIP)" },
    { "首领战：先顶 [?] 拿火球！躲避水雷/封路并反击", "BOSS: HIT '?' FOR FIREBALL! DODGE & COUNTER!" },
    { "首领二阶段：桥面裂开，水下暗流涌动！", "BOSS PHASE 2: BRIDGE SPLIT & TIDAL CURRENTS!" },
    { "首领狂暴三阶段：尖刺升起，能量封路加强！", "BOSS PHASE 3 ENRAGED: SPIKES & BARRIERS ACTIVE!" },
    { "警告：存档写入失败（目录只读或磁盘错误），请查看 dino_log.txt", "WARN: ATOMIC SAVE WRITE FAILED (READ-ONLY OR DISK ERR - SEE dino_log.txt)" },
    { "已自动将旧版 v%u 存档升级至 v3，通关与按键进度已完整保留！", "MIGRATED LEGACY v%u SAVE TO v3 (PROGRESS & KEYS PRESERVED!)" },
    { "警告：存档损坏或不兼容（已备份至 dino_save.dat.bak），已重置默认", "WARN: SAVE CORRUPT/INCOMPATIBLE (BACKED UP TO .bak); RESET TO DEFAULTS" },
    { "错误：关卡文件加载失败！请查看 dino_log.txt", "ERROR: LEVEL LOAD FAILED! (SEE dino_log.txt)" },
    { "发现隐藏秘密路线！", "SECRET ROUTE DISCOVERED!" },
    { "警报！机械追击者启动，快向前冲刺！", "ALERT! PURSUER ACTIVATED - SPRINT AHEAD!" },
    { "载具启动！在移动中注意跳跃躲避与射击", "VEHICLE ACTIVE! JUMP & SHOOT WHILE RIDING!" },
    { "角色切换冷却中！请等待 %.1f 秒", "ROLE SWAP ON COOLDOWN! (%.1fS)" },
    { "请在地面站稳后再切换恐龙角色！", "LAND ON SOLID GROUND TO SWAP DINO!" },
    { "水中或水栅栏内无法切换为非潜水恐龙！", "CANNOT SWAP TO NON-DIVER IN WATER OR GRATE!" },
    { "倒置重力下无法切换非反重力恐龙！请先按 [E] 恢复正向重力", "FLIP BACK UPRIGHT ([E]) BEFORE LEAVING ASTRO-GRAV!" },

    // Puzzle Clue Wall Boards
    { "墙面线索：按顺序触发符文", "WALL CLUE: HIT IN ORDER" },
    { "顺序：%d -> %d -> %d  （进度 %d/3）", "ORDER: %d -> %d -> %d (%d/3)" },
    { "3-SAT 电路锁（全部变绿即可开门）", "3-SAT LOCK (ALL GREEN TO OPEN)" },
    { "子集和砝码锁 {2, 4, 5, 7, 9}", "SUBSET-SUM LOCK {2, 4, 5, 7, 9}" },
    { "当前总和：%02d / %02d  %s", "SUM: %02d / %02d  %s" },
    { "【已解锁】", "[OPEN!]" },
    { "【锁定中】", "[LOCKED]" },

    // Error Dialogs
    { "小恐龙大冒险 - 启动错误", "Dino Adventure - Launch Error" },
    { "游戏窗口或平台资源初始化失败，详情已记录至 dino_log.txt。", "Failed to initialize window or platform resources. See dino_log.txt." },
    { "小恐龙大冒险 - 关卡加载失败", "Dino Adventure - Level Load Error" },
    { "找不到或无法解析关卡文件，请确认 levels 目录完整（详情见 dino_log.txt）。", "Could not find or parse level file. Verify levels/ folder (see dino_log.txt)." },
    { "小恐龙大冒险 - 存档写入失败", "Dino Adventure - Save Write Error" },
    { "无法将进度原子写入程序目录或本地应用数据目录（可能为只读或权限受限），详情请查看 dino_log.txt。", "Failed to atomically write save data to both exe folder and LocalAppData (read-only or permission denied). See dino_log.txt." },

    // In-World Tutorial Signposts (Item 7)
    { "【教学提示牌】", "[TUTORIAL SIGN]" },
    { "基础操作：A/D移动，空格轻点低跳、长按高跳，Shift冲刺。踩怪可连跳！地面站稳按 1/2/3 或 Q 切恐龙（1.5秒冷却）。",
      "BASICS: A/D move, Space variable jump, Shift sprint. Chain stomps! Stand on ground & press 1/2/3 or Q to swap dino (1.5s CD)." },
    { "武器与机关：向上顶 [?] 砖块获得火球武器（按 F 发射，冷却1秒）！顶黄红开关 [S] 开铁门，触发红黄水晶 [Q] 可反转水流方向。",
      "WEAPON & SWITCH: Bonk '?' for fireball ([F], 1.0s CD)! Hit switch [S] to open the gate, and crystal [Q] to reverse water currents." },
    { "空中水道与隐藏路线：按 [2] 切潜水龙进入上方水道，按住 Shift 极速冲刺！更上方藏有秘密宝石与紫色隐藏出口。",
      "AQUEDUCT & SECRETS: Swap to [2] Diver to swim the upper canal (hold Shift for Hydro-Boost)! Hidden gems & secret exit lie above." },
    { "顺序符文谜题：观察左侧石碑显示的顺序（2->3->1），依次顶撞或射击对应编号符文即可开启紫色大门！",
      "SEQUENCE PUZZLE: Read the order on the clue tablet (2->3->1) and bonk/shoot the numbered runes in exact order to unlock the vault!" },
    { "水域规则与放水联动：非潜水龙落水会直接重置回存档点！先开门再触发水阀(v)，蓄水后浮台(R)会自动升起。前方可乘气垫艇！",
      "WATER & FLOOD CHAIN: Non-divers reset on water contact! Open gate -> hit valve(v) -> flood raises rafts(R). Ride the hover-skiff ahead!" },
    { "随时反重力与反刺行走：按 [3] 切反重力龙，按 E 随时(含空中)反转重力！尖刺背面安全可踩：正立踩倒刺(V)，倒立踩正刺(A)。",
      "GRAVITY & SPIKE WALK: Use [3] Astro-Grav and press [E] anytime to flip! Spike backs are walkable: V upright, A when inverted." },
    { "延迟踏板与守恒开关：踩下橙色踏板(@)后等待3秒自动开启紫门；双色守恒开关(K)会互斥切换A/B两组门。",
      "DELAY PAD & TOGGLE: Step on orange pad(@) for a 3s delayed vault unlock; dual toggle(K) swaps Gate A and Gate B exclusively." },
    { "3-SAT 电路谜题 & 矿车：切换 X1/X2/X3 让面板4条逻辑全变绿(X1=1,X2=0,X3=1)即可开门！上方轨道还有矿车载具可乘坐。",
      "3-SAT LOCK & MINECART: Toggle X1/X2/X3 until all 4 clauses turn green (X1=1,X2=0,X3=1)! Ride the minecart on the upper track too." },
    { "子集和谜题 & 追逐警报：挑选权重 {2,4,5,7,9} 使总和正好等于 13（例如 4+9 或 2+4+7）开门！门后有追击者，请全速前进！",
      "SUBSET-SUM & CHASE: Pick weights from {2,4,5,7,9} summing to 13 (4+9 or 2+4+7) to open! Sprint fast through the pursuer corridor ahead!" },
    { "首领战指南：先顶左右 [?] 拿火球！首领有3阶段地形变化与8种招式（水中也会投雷/召怪），趁头冠变绿踩击或火球猛攻！",
      "BOSS GUIDE: Bonk '?' for fireballs! Boss shifts arena across 3 phases with 8 moves (including depth mines). Stomp green crown or fire!" }
};

inline const char* Tr(Language lang, TextId id) noexcept {
    if (id >= T_COUNT) return "";
    return (lang == LANG_EN) ? kTexts[id].en : kTexts[id].zh;
}

} // namespace dino
