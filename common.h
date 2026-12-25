/* =====================================================================
 *  个人记账与消费分析系统 · 命令行版（多文件分工版）
 *  =====================================================================
 *  文件   ：common.h  ——  公共头文件（四个模块共用）
 *  负责人 ：全组共同维护；新增公共类型、公共工具函数时改这一个文件
 *  内容   ：1. 界面/容量常量        2. 核心数据结构（账户、账单、模板、预算…）
 *           3. 全局数据 extern 声明  4. 界面配色
 *           5. 公共工具函数（字符串、日期、金额、分隔符拆分）
 *
 *  编译方法（MinGW-w64，在本目录执行）：
 *      g++ -o cli.exe common.h core.cpp stat.cpp data.cpp ui.cpp main.cpp ^
 *          -fexec-charset=GBK -std=c++11 -Wall
 *  说明：-fexec-charset=GBK 把源码里的 UTF-8 中文字面量转成 GBK，
 *        再配合 SetConsoleOutputCP(936)，控制台才不乱码。
 *        源码语法是纯 C 风格（只用 struct、数组、函数，没有 class / STL），
 *        用 .cpp 只是为了让统计模块以后能直接链接 EasyX 画图。
 *
 *  模块划分：
 *      成员 A  core.cpp  账户与记账核心（含模板、转账、周期账单、筛选）
 *      成员 B  stat.cpp  统计报表与图表绘制（含预算读取、健康评分）
 *      成员 C  data.cpp  导入导出、备份回滚、年度报告
 *      成员 D  ui.cpp    界面菜单与控制台交互；main.cpp 程序入口
 * ===================================================================== */

#ifndef PERSONAL_FINANCE_COMMON_H
#define PERSONAL_FINANCE_COMMON_H

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <direct.h>
#include <conio.h>


/* =====================================================================
 *  一、界面常量
 * ===================================================================== */
/* 多用户：每个用户一份独立的数据目录，账本互不干扰。
   密码按用户要求明文保存，忘记时可以打开 data/users.txt 直接看。 */
#define USER_LIST_FILE_PATH   "data/users.txt"   /* 用户名单：用户名|密码|注册日期|数据目录名 */
#define USER_DATA_ROOT        "data"             /* 所有用户数据目录的上级目录 */
#define MAX_USER_ACCOUNT_COUNT 32                /* 最多 32 个用户 */
#define USER_NAME_MAX_LEN      24                /* 用户名最长 23 个字符 */
#define USER_PASSWORD_MAX_LEN  24                /* 密码最长 23 个字符 */
#define USER_FOLDER_MAX_LEN    64                /* 数据目录名最长 63 个字符 */
#define PATH_TEXT_MAX_LEN      320               /* 拼出来的文件路径最长 319 个字符 */

#define BACKUP_KEEP_COUNT   5                   /* 最多保留 5 个备份版本（题目要求） */

#define MAX_ACCOUNT_COUNT            16         /* 最多 16 个账户 */
#define MAX_BILL_RECORD_COUNT        4000       /* 最多 4000 条账单 */
#define MAX_TEMPLATE_COUNT           24         /* 最多 24 个快速记账模板 */
#define MAX_RECURRING_COUNT          24         /* 最多 24 条周期账单 */
#define MAX_SAVING_GOAL_COUNT        12         /* 最多 12 个储蓄目标 */
#define MAX_GOAL_DEPOSIT_COUNT       24         /* 一个储蓄目标最多记 24 笔存入 */
#define MAX_MONTHLY_BUDGET_COUNT     36         /* 最多存 36 个月的预算 */
#define MAX_BUDGET_CATEGORY_COUNT    16         /* 一个月最多 16 条分类预算 */
#define MAX_PRIMARY_CATEGORY_COUNT   10         /* 一级分类最多 10 个 */
#define MAX_SECONDARY_CATEGORY_COUNT 6          /* 每个一级分类下最多 6 个二级分类 */

#define BILL_TYPE_EXPENSE   0                   /* 账单类型：支出 */
#define BILL_TYPE_INCOME    1                   /* 账单类型：收入 */
#define BILL_TYPE_TRANSFER  2                   /* 账单类型：账户之间转账 */

#define SCREEN_WIDTH_CHARS   100                /* 界面宽度：100 个字符 */
#define SCREEN_HEIGHT_CHARS   46                /* 界面高度：46 行 */
extern int screenRowCount;
extern int screenColumnCount;
/* =====================================================================
 *  二、核心数据结构
 *      说明：所有"一条记录"都用 struct 表示，全局只有一份内存数组，
 *            读写数据文件、统计、界面显示都围绕这几个结构体展开。
 * ===================================================================== */

typedef float Money;                            /* 金额统一用 float，保留 2 位小数 */

/* 账户：现金、银行卡、电子钱包 */
typedef struct {
    int   id;                                   /* 账户编号，唯一，自增 */
    char  name[24];                             /* 账户名，如"招商银行" */
    int   type;                                 /* 0 现金  1 银行卡  2 电子钱包 */
    Money initialBalance;                       /* 初始余额（建账户时填的钱） */
} AccountRecord;

/* 账单：一笔收入、一笔支出，或一次账户间转账 */
typedef struct {
    int   id;                                   /* 账单编号，唯一，自增 */
    int   type;                                 /* BILL_TYPE_EXPENSE / INCOME / TRANSFER */
    Money amount;                               /* 金额（正数，方向由 type 决定） */
    char  primaryCategory[24];                  /* 一级分类，如"餐饮" */
    char  secondaryCategory[24];                /* 二级分类，如"外卖"，可为空 */
    int   accountId;                            /* 所属账户；转账时表示"转出账户" */
    int   targetAccountId;                      /* 转账的"转入账户"；非转账为 0 */
    Money transferFee;                          /* 转账手续费；非转账为 0 */
    char  billDate[12];                         /* 日期，格式 YYYY-MM-DD */
    char  noteText[72];                             /* 备注，用户自己写 */
    char  tagText[64];                          /* 标签，多个用英文逗号分隔 */
    int   recurringRuleId;                      /* 由哪条周期规则自动生成；手工录入为 0 */
} BillRecord;

/* 快速记账模板：把"午餐 15 元 餐饮/午餐 微信"存成一条，下次一键入账 */
typedef struct {
    int   id;                                   /* 模板编号 */
    char  name[32];                             /* 模板名，如"午餐" */
    int   type;                                 /* 收入还是支出 */
    Money amount;                               /* 默认金额 */
    char  primaryCategory[24];                  /* 默认一级分类 */
    char  secondaryCategory[24];                /* 默认二级分类 */
    int   accountId;                            /* 默认账户 */
    char  noteText[72];                             /* 默认备注 */
    int   isTemplateEnabled;                    /* 1 可用；0 已删除 */
} QuickTemplate;

/* 周期账单：房租、订阅这类固定支出，每隔若干天自动补一笔 */
typedef struct {
    int   id;                                   /* 规则编号 */
    char  name[32];                             /* 规则名，如"房租" */
    Money amount;                               /* 每次金额 */
    char  primaryCategory[24];                  /* 一级分类 */
    char  secondaryCategory[24];                /* 二级分类 */
    int   accountId;                            /* 扣款账户 */
    int   intervalDays;                         /* 周期长度：每多少天自动入账一次 */
    int   enabled;                              /* 1 启用；0 停用 */
    char  lastGeneratedDate[12];                /* 上次生成到哪天（YYYY-MM-DD），防止重复生成 */
} RecurringRule;

/* 储蓄存入记录：钱从哪个账户扣的、扣了多少、哪天存的。
   账户余额是"现算"的，所以只要记下这笔存入，那个账户的余额就会自动少这么多；
   销毁储蓄目标时把这些记录一起删掉，钱就自动回到原账户。 */
typedef struct {
    int   depositAccountId;                      /* 从哪个账户扣的钱（账户编号） */
    Money depositAmount;                         /* 这一笔存了多少钱 */
    char  depositDate[12];                       /* 存入日期，格式 YYYY-MM-DD */
} GoalDeposit;

/* 储蓄目标：攒钱买什么，进度条显示完成度 */
typedef struct {
    int   id;                                   /* 目标编号 */
    char  name[32];                             /* 目标名，如"旅游基金" */
    Money targetAmount;                         /* 目标金额 */
    Money savedAmount;                          /* 已存金额（等于下面各笔存入之和） */
    char  deadlineDate[12];                     /* 截止日期 */
    int   isGoalActive;                         /* 1 进行中；0 已完成/关闭 */
    int   depositCount;                         /* 已经存了几笔 */
    GoalDeposit deposits[MAX_GOAL_DEPOSIT_COUNT];   /* 存入明细：钱从哪个账户来 */
} SavingGoal;

/* 月度预算：一个月一条，含总预算和若干条分类预算 */
typedef struct {
    char  month[8];                             /* 所属月份 YYYY-MM */
    Money totalBudgetAmount;                    /* 本月总预算 */
    int   categoryBudgetCount;                  /* 有几条分类预算 */
    char  primaryCategory[MAX_BUDGET_CATEGORY_COUNT][24];   /* 分类名 */
    Money categoryAmounts[MAX_BUDGET_CATEGORY_COUNT];       /* 对应分类预算额 */
} MonthlyBudget;

/* 分类统计结果：统计报表、饼图、Top 排行都用它装数据 */
typedef struct {
    char  name[24];                             /* 分类名 */
    Money totalAmount;                          /* 该分类合计金额 */
    int   billCount;                            /* 该分类一共几笔 */
} CategorySummary;

/* 备份文件描述：备份列表页要显示文件名、时间、大小 */
typedef struct {
    char   name[64];                            /* 文件名，如 backup_20261214_213000_auto.db */
    char   path[320];                           /* 完整相对路径 backup/xxx.db */
    long   size;                                /* 文件字节数 */
    time_t mtime;                               /* 文件修改时间，用来排序 */
} BackupFileItem;

/* CSV 导入结果：成功多少、跳过多少、坏行多少 */
typedef struct {
    int   ok;                                   /* 成功导入条数 */
    int   bad;                                  /* 坏行条数（格式不对，已跳过） */
    int   dup;                                  /* 重复记录条数（已跳过） */
    char  msg[200];                             /* 给用户看的提示文字 */
} CsvImportResult;

/* 消费健康评分结果 */
typedef struct {
    int   total;                                /* 总分 0-100 */
    int   save;                                 /* 储蓄能力得分（满分 40） */
    int   bud;                                  /* 预算执行得分（满分 35） */
    int   mix;                                  /* 消费结构得分（满分 15） */
    int   stable;                               /* 支出稳定性得分（满分 10） */
    const char* level;                          /* 等级文字：优秀/良好/... */
    WORD  col;                                  /* 该等级对应的颜色 */
} HealthScoreResult;

/* 记账表单：分步向导在内存里暂存用户填的内容，确认后才落成一条账单 */
typedef struct {
    int   type;                                 /* 账单类型 */
    Money amount;                               /* 金额 */
    char  primaryCategory[24];                  /* 一级分类 */
    char  secondaryCategory[24];                /* 二级分类 */
    int   accountId;                            /* 账户 */
    int   targetAccountId;                      /* 转账目标账户 */
    Money transferFee;                          /* 转账手续费 */
    char  billDate[12];                         /* 日期 */
    char  noteText[72];                             /* 备注 */
    char  tagText[64];                          /* 标签 */
    int   skipDateAndTagSteps;                  /* 1 = 这是模板或周期规则：不问日期和标签（真正入账时日期取当天） */
} BillEditForm;

/* 年度报告：由 data 模块算好，界面直接拿去显示 */
typedef struct {
    int    year;                                /* 年份 */
    Money  totalIncome;                         /* 全年收入 */
    Money  totalExpense;                        /* 全年支出 */
    Money  balanceAmount;                       /* 全年结余 */
    double savingRatePercent;                   /* 全年储蓄率（百分比） */
    Money  monthlyIncome[12];                   /* 1-12 月收入 */
    Money  monthlyExpense[12];                  /* 1-12 月支出 */
    CategorySummary topCategories[5];           /* 全年支出前 5 名分类 */
    int    topCategoryCount;                    /* 实际有几个（不足 5 个时） */
} AnnualReportData;

/* 用户账号：登录用的用户名和密码，密码明文保存（用户要求，防止忘记） */
typedef struct {
    char userName[USER_NAME_MAX_LEN];            /* 登录用户名，如"张三" */
    char password[USER_PASSWORD_MAX_LEN];        /* 登录密码，明文 */
    char registerDate[12];                       /* 注册日期，格式 YYYY-MM-DD */
    char folderName[USER_FOLDER_MAX_LEN];        /* 这个用户的数据目录名，如"张三" */
} UserAccount;

/* =====================================================================
 *  三、全局数据（定义写在 core.cpp / ui.cpp 里，其他模块用 extern 引用）
 *      整个程序只维护这一份内存数据，改完调 saveAllDataToFile() 落盘。
 * ===================================================================== */

/* ---- 多用户：谁登录了、数据存哪（定义在 data.cpp） ---- */
extern UserAccount allUserAccounts[MAX_USER_ACCOUNT_COUNT];   /* 全部用户 */
extern int         userAccountCount;                          /* 用户个数 */
extern int         currentUserIndex;                          /* 当前登录的是第几个用户；-1 表示未登录 */
extern char        activeUserFolder[PATH_TEXT_MAX_LEN];       /* 当前用户的数据目录，如 data/张三 */
extern char        activeDataFilePath[PATH_TEXT_MAX_LEN];     /* 当前用户的数据文件，如 data/张三/finance.db */
extern char        activeBackupFolder[PATH_TEXT_MAX_LEN];     /* 当前用户的备份目录，如 data/张三/backup */
extern AccountRecord  allAccountRecords[MAX_ACCOUNT_COUNT];   /* 全部账户 */
extern int            accountRecordCount;                     /* 账户个数 */

extern BillRecord     allBillRecords[MAX_BILL_RECORD_COUNT];  /* 全部账单 */
extern int            billRecordCount;                        /* 账单条数 */

extern QuickTemplate  allTemplates[MAX_TEMPLATE_COUNT];       /* 记账模板 */
extern int            templateCount;

extern RecurringRule  allRecurringRules[MAX_RECURRING_COUNT]; /* 周期账单规则 */
extern int            recurringRuleCount;

extern SavingGoal     allSavingGoals[MAX_SAVING_GOAL_COUNT];  /* 储蓄目标 */
extern int            savingGoalCount;

extern MonthlyBudget  allMonthlyBudgets[MAX_MONTHLY_BUDGET_COUNT];  /* 月度预算 */
extern int            monthlyBudgetCount;

/* 各表下一条记录的编号（保证 id 不重复） */
extern int nextAccountId, nextBillId, nextTemplateId, nextRecurringId, nextGoalId;

/* 按日期从新到旧排好的账单下标表：列表页、最近流水都按这个顺序取 */
extern int sortedBillIndexList[MAX_BILL_RECORD_COUNT];
extern int sortedBillCount;

/* 流水页的筛选条件（由界面写，core 模块读） */
extern int  filterBillType;          /* -1 全部 / 0 支出 / 1 收入 / 2 转账 */
extern char filterMonthText[8];      /* "2026-12"；空表示不限月份 */
extern int  filterIgnoreMonth;       /* 1 表示跨所有月份 */
extern char filterTagText[24];       /* 标签筛选，空表示不限 */
extern char filterKeywordText[64];   /* 备注关键字 */
extern int  filterWeekdayOnly;       /* 1 只看工作日（周一至周五） */

/* 控制台句柄与默认颜色（ui.cpp 里赋值） */
extern HANDLE consoleOutputHandle;
extern WORD   consoleNormalAttribute;
extern int    screenRowCount;        /* 运行时真实可见行数（ui.cpp 里赋值），底部定位用 */

/* =====================================================================
 *  四、界面配色
 *      整个程序只用下面这几种颜色，避免花里胡哨：
 *      正文浅灰、次要深灰、强调青、收入绿、支出红、预警黄、标题蓝底。
 * ===================================================================== */
#define UI_TEXT      (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)      /* 正文 */
#define UI_STRONG    (UI_TEXT | FOREGROUND_INTENSITY)                           /* 强调文字 */
#define UI_WEAK      (FOREGROUND_INTENSITY)                                     /* 次要说明 */
#define UI_MAIN      (FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY)/* 主色：青 */
#define UI_INCOME    (FOREGROUND_GREEN | FOREGROUND_INTENSITY)                  /* 收入：绿 */
#define UI_EXPENSE   (FOREGROUND_RED | FOREGROUND_INTENSITY)                    /* 支出：红 */
#define UI_WARN      (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY) /* 预警：黄 */
#define UI_TITLE_BG  (BACKGROUND_BLUE)                                          /* 标题条底色 */

/* =====================================================================
 *  五、公共工具函数
 *      这些函数四个模块都要用，写成 static inline 放在头文件里，
 *      每个 .cpp 各自编译一份，省掉一个 common.cpp，也不会重复定义。
 * ===================================================================== */

/* 把 Win32 错误码转成可读描述，失败时退回十六进制码 */
static inline void printWin32Error(DWORD err)
{
    char *msg = NULL;
    DWORD n = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPSTR)&msg, 0, NULL);

    if (n && msg)
    {
        /* FormatMessage 尾部常带 \r\n，去掉更干净 */
        while (n > 0 && (msg[n - 1] == '\r' || msg[n - 1] == '\n'))
            msg[--n] = 0;
        fprintf(stderr, "[错误 %lu] %s\n", err, msg);
        LocalFree(msg);
    }
    else
    {
        fprintf(stderr, "[错误 %lu] (无系统描述)\n", err);
    }
}

/* 打印错误；fatal=1 时终止程序 */
static inline void consoleError(const char *where, DWORD err, int fatal)
{
    fprintf(stderr, "%s 失败: ", where);
    printWin32Error(err);
    if (fatal)
    {
        fprintf(stderr, "程序无法继续，按任意键退出...\n");
        system("pause");
        exit(EXIT_FAILURE);
    }
}

/* 安全拷贝字符串：最多写入 capacity-1 个字符，并保证结尾有 \0 */
static inline void copyStringLimited(char* d, const char* s, int capacity)
{
    int i = 0;
    if (!d || capacity <= 0) return;
    if (!s) { d[0] = 0; return; }
    while (s[i] && i < capacity - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

/* 去掉字符串首尾的空格、制表符与换行 */
static inline char* trimWhitespace(char* s)
{
    char* p = s;
    char* e;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    e = p + strlen(p);
    while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) e--;
    *e = 0;
    return p;
}

/* 计算字符串在控制台占的显示宽度（一个汉字算 2 格） */
static inline int measureDisplayWidth(const char* s)
{
    int w = 0;
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
        if (*p < 0x80) { w++; p++; }
        else { w += 2; p += 2; }
    }
    return w;
}

/* 按显示宽度截断或补空格，保证表格每一列都对齐 */
static inline void fitStringToWidth(char* dst, const char* src, int maxW)
{
    int w = 0;
    int i = 0;
    const unsigned char* p = (const unsigned char*)src;
    dst[0] = 0;
    while (*p) {
        int step = (*p < 0x80) ? 1 : 2;
        int add = step;
        if (w + add > maxW) break;
        memcpy(dst + i, p, step);
        i += step;
        w += add;
        p += step;
    }
    dst[i] = 0;
}

/* 取今天的日期文本，格式 YYYY-MM-DD */
static inline void getTodayDateText(char* outputText)
{
    time_t t = time(NULL);
    struct tm* lt = localtime(&t);
    sprintf(outputText, "%04d-%02d-%02d", lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
}

/* 取当前月份文本，格式 YYYY-MM */
static inline void getCurrentMonthText(char* outputText)
{
    time_t t = time(NULL);
    struct tm* lt = localtime(&t);
    sprintf(outputText, "%04d-%02d", lt->tm_year + 1900, lt->tm_mon + 1);
}

/* 取当前年份，例如 2026 */
static inline int getCurrentYear(void)
{
    time_t t = time(NULL);
    struct tm* lt = localtime(&t);
    return lt->tm_year + 1900;
}

/* 计算某年某月有多少天（含闰年判断） */
static inline int getDaysInMonth(int y, int m)
{
    static const int d[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) return 30;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return d[m];
}

/* 把 2026/12/1、20261201 等写法统一成 2026-12-01；解析失败时输出空串 */
static inline void normalizeDateText(const char* in, char* outputText)
{
    int y = 0, m = 0, d = 0;
    char sep1 = 0, sep2 = 0;
    char textBuffer[32];
    char* p;
    int n;
    outputText[0] = 0;                               /* 修复：解析失败返回空串，不再默认改成今天 */
    copyStringLimited(textBuffer, in, 32);
    p = trimWhitespace(textBuffer);
    if (strlen(p) == 8) {                            /* 修复：支持 20261201 这种 8 位纯数字日期 */
        int i, allDigit = 1;
        for (i = 0; i < 8; i++) if (p[i] < '0' || p[i] > '9') { allDigit = 0; break; }
        if (allDigit) {
            y = (p[0] - '0') * 1000 + (p[1] - '0') * 100 + (p[2] - '0') * 10 + (p[3] - '0');
            m = (p[4] - '0') * 10 + (p[5] - '0');
            d = (p[6] - '0') * 10 + (p[7] - '0');
            n = 5;
        } else {
            n = sscanf(p, "%d%c%d%c%d", &y, &sep1, &m, &sep2, &d);
        }
    } else {
        n = sscanf(p, "%d%c%d%c%d", &y, &sep1, &m, &sep2, &d);
    }
    if (n >= 1) { if (y < 100) y += 2000; }
    if (n < 3) return;                               /* 修复：解析不出年月日，返回空串 */
    if (n < 5) d = 1;
    if (y < 1970 || y > 2200) return;                /* 修复：年份不合法也算解析失败 */
    if (m < 1 || m > 12) return;
    if (d < 1) d = 1;
    if (d > getDaysInMonth(y, m)) d = getDaysInMonth(y, m);
    sprintf(outputText, "%04d-%02d-%02d", y, m, d);
}

/* 检查日期文本是否合法（月份 1-12、日 1-31） */
static inline int isValidDateText(const char* s)
{
    int y, m, d;
    if (strlen(s) != 10) return 0;
    if (s[4] != '-' || s[7] != '-') return 0;
    if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) return 0;
    if (y < 1970 || y > 2200 || m < 1 || m > 12) return 0;
    if (d < 1 || d > getDaysInMonth(y, m)) return 0;
    return 1;
}

/* 月份加减：delta=-1 表示上个月，+1 表示下个月 */
static inline void addMonthsToMonthText(const char* yearMonthText, int delta, char* outputText)
{
    int y = 0, m = 0;
    sscanf(yearMonthText, "%d-%d", &y, &m);
    m += delta;
    while (m < 1) { m += 12; y--; }
    while (m > 12) { m -= 12; y++; }
    sprintf(outputText, "%04d-%02d", y, m);
}

/* 日期加减天数：把 YYYY-MM-DD 往后（或往前）推 days 天。
   周期账单按天补账时用它算"下一次是哪天" */
static inline void addDaysToDateText(const char* dateText, int days, char* outputText)
{
    int y = 0, m = 0, d = 0;
    struct tm dateValue;
    time_t seconds;
    struct tm* result;

    if (sscanf(dateText, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) {
        copyStringLimited(outputText, dateText, 12);     /* 日期不合法就原样返回 */
        return;
    }
    memset(&dateValue, 0, sizeof(dateValue));
    dateValue.tm_year  = y - 1900;
    dateValue.tm_mon   = m - 1;
    dateValue.tm_mday  = d;
    dateValue.tm_hour  = 12;          /* 定在中午，避免夏令时切换导致差一天 */
    dateValue.tm_isdst = -1;
    seconds = mktime(&dateValue);
    if (seconds == (time_t)-1) { copyStringLimited(outputText, dateText, 12); return; }

    seconds += (time_t)days * 86400;
    result = localtime(&seconds);
    if (!result) { copyStringLimited(outputText, dateText, 12); return; }
    sprintf(outputText, "%04d-%02d-%02d", result->tm_year + 1900, result->tm_mon + 1, result->tm_mday);
}

/* 判断某天是不是周六或周日（工作日筛选用） */
static inline int isWeekendDate(const char* dateText)
{
    int y, m, d;
    int w;
    struct tm t;
    if (sscanf(dateText, "%d-%d-%d", &y, &m, &d) != 3) return 0;
    memset(&t, 0, sizeof(t));
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    mktime(&t);
    w = t.tm_wday;
    return (w == 0 || w == 6);
}

/* 金额转文本并加千分位，例如 12345.6 转成 12,345.60 */
static inline void formatMoneyText(Money v, char* outputText)
{
    char textBuffer[64];
    char* p;
    int len, i, k = 0;
    char tempText[64];
    sprintf(textBuffer, "%.2f", v < 0 ? -v : v);
    p = strchr(textBuffer, '.');
    len = (int)(p - textBuffer);
    for (i = 0; i < len; i++) {
        tempText[k++] = textBuffer[i];
        if ((len - i - 1) % 3 == 0 && i != len - 1) tempText[k++] = ',';
    }
    tempText[k] = 0;
    sprintf(outputText, "%s%s", v < 0 ? "-" : "", tempText);
}

/* 在金额文本前加负号，用于支出列的右对齐显示 */
static inline char* prefixMinusSign(const char* amountValue)
{
    static char ring[6][48];
    static int k = 0;
    char* p = ring[k++ % 6];
    sprintf(p, "-%s", amountValue);
    return p;
}

/* 把用户输入的金额文本转成数值，非法输入按 0 处理 */
static inline Money parseMoneyText(const char* s)
{
    Money v = atof(s);
    if (v < 0) v = -v;
    v = floor(v * 100 + 0.5) / 100;
    return v;
}

/* 按竖线拆分数据文件里的一行，返回字段个数。
   修复：支持 \| 和 \\ 转义，字段里可以安全保存竖线和反斜杠 */
static inline int splitDelimitedLine(char* s, char* outputText[], int maxN)
{
    int n = 0;
    char* p;
    char* w;
    if (maxN <= 0) return 0;
    w = s;
    outputText[n++] = w;
    for (p = s; ; p++) {
        if (*p == '\\' && (p[1] == '|' || p[1] == '\\')) {
            *w++ = p[1];
            p++;
        } else if (*p == '|') {
            *w++ = 0;
            if (n < maxN) outputText[n++] = w;
        } else {
            *w++ = *p;
            if (*p == 0) break;
        }
    }
    return n;
}

#endif /* PERSONAL_FINANCE_COMMON_H */
