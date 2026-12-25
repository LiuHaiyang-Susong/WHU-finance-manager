/* =====================================================================
 *  core.cpp  ——  core 模块：账户与记账核心
 *  ---------------------------------------------------------------------
 *  负责人：成员 A
 *  职责  ：账户体系、收支账单增删、转账、快速记账模板、周期账单自动入账、
 *          账单筛选，以及"记一笔 / 流水明细 / 账户转账 / 模板 / 周期账单"五个页面。
 *  依赖  ：common.h（类型与工具），不依赖其他模块
 * ===================================================================== */

/* 四个模块的头文件统一包含：页面会跨模块调用，写全避免漏声明 */
#include "common.h"
#include "core.h"
#include "stat.h"
#include "data.h"
#include "ui.h"

/* =====================================================================
 *  零、本模块负责的全局数据
 *      整个程序只维护这一份内存数据：所有模块看到的都是同一份数组，
 *      通过 common.h 里的 extern 声明访问，避免到处传参。
 * ===================================================================== */
AccountRecord  allAccountRecords[MAX_ACCOUNT_COUNT];      /* 全部账户 */
int            accountRecordCount = 0;                    /* 账户个数 */

BillRecord     allBillRecords[MAX_BILL_RECORD_COUNT];     /* 全部账单 */
int            billRecordCount = 0;                       /* 账单条数 */

QuickTemplate  allTemplates[MAX_TEMPLATE_COUNT];          /* 记账模板 */
int            templateCount = 0;

RecurringRule  allRecurringRules[MAX_RECURRING_COUNT];    /* 周期账单规则 */
int            recurringRuleCount = 0;

SavingGoal     allSavingGoals[MAX_SAVING_GOAL_COUNT];     /* 储蓄目标 */
int            savingGoalCount = 0;

MonthlyBudget  allMonthlyBudgets[MAX_MONTHLY_BUDGET_COUNT];  /* 月度预算 */
int            monthlyBudgetCount = 0;

/* 各表下一条记录的编号，保证 id 不重复 */
int nextAccountId = 1, nextBillId = 1, nextTemplateId = 1;
int nextRecurringId = 1, nextGoalId = 1;

/* 按日期排序后的账单下标表：显示列表时按这个顺序取，不破坏原始数组 */
int sortedBillIndexList[MAX_BILL_RECORD_COUNT];
int sortedBillCount = 0;

/* 流水页筛选条件 */
int  filterBillType = -1;      /* -1 全部；0 支出；1 收入；2 转账 */
char filterMonthText[8] = "";  /* 指定月份；空表示不限 */
int  filterIgnoreMonth = 0;    /* 1 表示跨所有月份 */
char filterTagText[24] = "";   /* 标签 */
char filterKeywordText[64] = ""; /* 备注关键字 */
int  filterWeekdayOnly = 0;    /* 1 只看工作日 */

/* =====================================================================
 *  分类字典：第一列是一级分类，后面是它的二级分类
 *  改分类只改这两张表，界面、录入、统计会自动跟着变。
 * ===================================================================== */
static const char* EXPENSE_CATEGORY_TABLE[MAX_PRIMARY_CATEGORY_COUNT][MAX_SECONDARY_CATEGORY_COUNT + 1] = {
    { "餐饮", "早餐", "午餐", "晚餐", "外卖", "零食", NULL },
    { "交通", "公交", "地铁", "打车", "加油", "停车", NULL },
    { "购物", "日用", "服饰", "数码", "美妆", NULL },
    { "居住", "房租", "水电", "物业", "维修", NULL },
    { "娱乐", "电影", "游戏", "旅行", "运动", NULL },
    { "医疗", "门诊", "药品", "体检", NULL },
    { "教育", "书籍", "课程", "考试", NULL },
    { "人情", "红包", "礼物", "请客", NULL },
    { "其他", "杂项", "罚款", NULL },
    { NULL }
};

static const char* INCOME_CATEGORY_TABLE[7][MAX_SECONDARY_CATEGORY_COUNT + 1] = {
    { "工资", "月薪", "加班", "补贴", NULL },
    { "奖金", "年终奖", "绩效", NULL },
    { "理财", "利息", "基金", "分红", NULL },
    { "兼职", "外快", NULL },
    { "红包", "收礼", "退款", NULL },
    { "其他", "其他收入", NULL },
    { NULL }
};


/* =====================================================================
 *  一、分类字典（支出/收入各一套分类表）
 * ===================================================================== */

/* 取分类表首地址，支出和收入是两张不同的表 */
static const char* (*getCategoryTable(int type))[MAX_SECONDARY_CATEGORY_COUNT + 1]
{
    return (type == BILL_TYPE_INCOME) ? INCOME_CATEGORY_TABLE : EXPENSE_CATEGORY_TABLE;
}


/* 取一级分类的个数（支出、收入各一套分类表） */
int getPrimaryCategoryCount(int type)
{
    int n = 0;
    const char* (*tab)[MAX_SECONDARY_CATEGORY_COUNT + 1] = getCategoryTable(type);
    while (tab[n][0]) n++;
    return n;
}

/* 取第 index 个一级分类的名字 */
const char* getPrimaryCategoryName(int type, int i)
{
    return getCategoryTable(type)[i][0];
}

/* 取第 index 个一级分类下有几个二级分类 */
static int getSecondaryCategoryCount(int type, int i)
{
    int n = 0;
    const char* (*tab)[MAX_SECONDARY_CATEGORY_COUNT + 1] = getCategoryTable(type);
    while (tab[i][n + 1]) n++;
    return n;
}

/* 取某个一级分类下第 subIndex 个二级分类的名字 */
static const char* getSecondaryCategoryName(int type, int i, int j)
{
    return getCategoryTable(type)[i][j + 1];
}

/* 账单类型转中文：支出 / 收入 / 转账 */
const char* getBillTypeName(int t)
{
    if (t == BILL_TYPE_INCOME) return "收入";
    if (t == BILL_TYPE_TRANSFER) return "转账";
    return "支出";
}

/* 账户类型转中文：现金 / 银行卡 / 电子钱包 */
static const char* getAccountTypeName(int t)
{
    if (t == 0) return "现金";
    if (t == 1) return "银行卡";
    return "电子钱包";
}

/* 把"支出/收入/转账"解析成类型编号，认不出返回 -1 */
int parseBillTypeName(const char* s)
{
    if (!strcmp(s, "收入") || !strcmp(s, "in") || !strcmp(s, "1")) return BILL_TYPE_INCOME;
    if (!strcmp(s, "转账") || !strcmp(s, "trans") || !strcmp(s, "2")) return BILL_TYPE_TRANSFER;
    return BILL_TYPE_EXPENSE;
}


/* =====================================================================
 *  二、账户：查找、新建与余额计算
 * ===================================================================== */

/* 按账户编号查账户，找不到返回空指针 */
static AccountRecord* findAccountById(int id)
{
    int i;
    for (i = 0; i < accountRecordCount; i++) if (allAccountRecords[i].id == id) return &allAccountRecords[i];
    return NULL;
}

/* 按账户编号取账户名，找不到返回"未知账户" */
const char* getAccountNameById(int id)
{
    AccountRecord* a = findAccountById(id);
    return a ? a->name : "(已删除账户)";
}

/* 账户编号无效时退回第一个账户，避免出现空账户 */
static int resolveAccountIdOrDefault(int id)
{
    if (findAccountById(id)) return id;
    return accountRecordCount > 0 ? allAccountRecords[0].id : 0;
}

/* 按账户名查编号，CSV 导入时用来对上账户 */
int findAccountIdByName(const char* name)
{
    int i;
    for (i = 0; i < accountRecordCount; i++) if (!strcmp(allAccountRecords[i].name, name)) return allAccountRecords[i].id;
    return 0;
}

/* 新建账户，编号自增，返回新账户的编号 */
int addAccount(const char* name, int type, Money init)
{
    AccountRecord* a;
    if (accountRecordCount >= MAX_ACCOUNT_COUNT) return 0;
    a = &allAccountRecords[accountRecordCount++];
    memset(a, 0, sizeof(AccountRecord));
    a->id = nextAccountId++;
    copyStringLimited(a->name, name, 24);
    a->type = type;
    a->initialBalance = init;
    return a->id;
}

/* 算账户可用余额＝初始余额＋转入－转出－手续费＋收入－支出－已存进储蓄目标的钱 */
Money computeAccountBalance(int id)
{
    int i;
    Money v = 0;
    AccountRecord* a = findAccountById(id);
    if (!a) return 0;
    v = a->initialBalance;
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        if (b->type == BILL_TYPE_INCOME && b->accountId == id) v += b->amount;
        else if (b->type == BILL_TYPE_EXPENSE && b->accountId == id) v -= b->amount;
        else if (b->type == BILL_TYPE_TRANSFER) {
            if (b->accountId == id) v -= (b->amount + b->transferFee);
            if (b->targetAccountId == id) v += b->amount;
        }
    }
    /* 存进储蓄目标的钱已经被锁住，不能再当可用余额花 */
    v -= computeLockedAmountByAccount(id);
    return v;
}

/* 所有账户余额相加，再加上锁在储蓄目标里的钱，得到总资产 */
Money computeTotalAssets(void)
{
    int i;
    Money v = 0;
    for (i = 0; i < accountRecordCount; i++) v += computeAccountBalance(allAccountRecords[i].id);
    v += computeTotalLockedAmount();
    return v;
}

/* 按"可用余额"判断这笔账单扣不扣得起；收入不扣款，恒为 1 */
static int isAmountAffordable(int type, Money amount, Money transferFee, Money availableAmount)
{
    Money neededAmount;
    if (type != BILL_TYPE_EXPENSE && type != BILL_TYPE_TRANSFER) return 1;
    neededAmount = amount;
    if (type == BILL_TYPE_TRANSFER) neededAmount += transferFee;
    return availableAmount + 0.005 >= neededAmount;
}

/* 对外接口：拿账户当前可用余额来判断这笔账单扣不扣得起 */
int canAffordBillRecord(int type, Money amount, int accountId, Money transferFee)
{
    return isAmountAffordable(type, amount, transferFee, computeAccountBalance(accountId));
}

/* 某个账户里已经存进储蓄目标、被锁住的钱 */
Money computeLockedAmountByAccount(int accountId)
{
    int i, j;
    Money lockedAmount = 0;
    for (i = 0; i < savingGoalCount; i++) {
        SavingGoal* goal = &allSavingGoals[i];
        for (j = 0; j < goal->depositCount; j++)
            if (goal->deposits[j].depositAccountId == accountId)
                lockedAmount += goal->deposits[j].depositAmount;
    }
    return lockedAmount;
}

/* 所有储蓄目标里锁住的钱合计 */
Money computeTotalLockedAmount(void)
{
    int i, j;
    Money lockedAmount = 0;
    for (i = 0; i < savingGoalCount; i++) {
        SavingGoal* goal = &allSavingGoals[i];
        for (j = 0; j < goal->depositCount; j++) lockedAmount += goal->deposits[j].depositAmount;
    }
    return lockedAmount;
}

/* 往第 goalIndex 个储蓄目标里存一笔钱：从 accountId 这个账户扣款。
   余额不足、目标不存在、金额不为正、存入笔数已满都会失败，成功返回 1 */
int depositIntoSavingGoal(int goalIndex, int accountId, Money amount, const char* dateText)
{
    SavingGoal* goal;
    GoalDeposit* deposit;

    if (goalIndex < 0 || goalIndex >= savingGoalCount) return 0;
    if (amount <= 0) return 0;
    if (!findAccountById(accountId)) return 0;
    goal = &allSavingGoals[goalIndex];
    if (goal->depositCount >= MAX_GOAL_DEPOSIT_COUNT) return 0;
    /* 可用余额已经把锁住的钱扣掉了，这里再比一次，防止存成负数 */
    if (computeAccountBalance(accountId) + 0.005 < amount) return 0;

    deposit = &goal->deposits[goal->depositCount++];
    memset(deposit, 0, sizeof(GoalDeposit));
    deposit->depositAccountId = accountId;
    deposit->depositAmount = amount;
    copyStringLimited(deposit->depositDate, dateText, 12);
    goal->savedAmount += amount;
    return 1;
}

/* 销毁第 goalIndex 个储蓄目标：里面锁着的钱按来源退回各账户。
   余额是现算的，所以只要把存入明细一起删掉，钱就自动回到原账户 */
void removeSavingGoalAt(int goalIndex)
{
    int j;
    if (goalIndex < 0 || goalIndex >= savingGoalCount) return;
    for (j = goalIndex; j < savingGoalCount - 1; j++) allSavingGoals[j] = allSavingGoals[j + 1];
    savingGoalCount--;
}


/* 最近一次补账因为"余额不足"跳过了几条规则（周期账单页拿它提示用户） */
static int lastRecurringSkipCount = 0;

/* =====================================================================
 *  三、账单：新增、删除与排序索引
 * ===================================================================== */

/* 新增一条账单，编号自增，并同步更新排序索引 */
int addBillRecord(int type, Money amount, const char* primaryCategoryName, const char* secondaryCategoryName,
                   int accountId, int targetAccountId, Money transferFee, const char* dateText,
                   const char* noteText, const char* tagText, int recurringRuleId)
{
    BillRecord* b;
    if (billRecordCount >= MAX_BILL_RECORD_COUNT) return 0;
    b = &allBillRecords[billRecordCount++];
    memset(b, 0, sizeof(BillRecord));
    b->id = nextBillId++;
    b->type = type;
    b->amount = amount;
    copyStringLimited(b->primaryCategory, primaryCategoryName, 24);
    copyStringLimited(b->secondaryCategory, secondaryCategoryName, 24);
    b->accountId = resolveAccountIdOrDefault(accountId);
    b->targetAccountId = type == BILL_TYPE_TRANSFER ? resolveAccountIdOrDefault(targetAccountId) : 0;
    b->transferFee = type == BILL_TYPE_TRANSFER ? transferFee : 0;
    copyStringLimited(b->billDate, dateText, 12);
    copyStringLimited(b->noteText, noteText, 72);
    copyStringLimited(b->tagText, tagText, 64);
    b->recurringRuleId = recurringRuleId;
    return b->id;
}

/* 删除下标为 index 的账单，后面的记录整体前移 */
static void deleteBillRecordAt(int idx)
{
    int i;
    if (idx < 0 || idx >= billRecordCount) return;
    for (i = idx; i < billRecordCount - 1; i++) allBillRecords[i] = allBillRecords[i + 1];
    billRecordCount--;
}

/* qsort 用的比较函数：按日期从新到旧排列 */
static int compareBillByDateDesc(const void* a, const void* b)
{
    int ia = *(const int*)a;
    int ib = *(const int*)b;
    int c = strcmp(allBillRecords[ib].billDate, allBillRecords[ia].billDate);
    if (c) return c;
    return allBillRecords[ib].id - allBillRecords[ia].id;
}

/* 按日期重建"账单排序下标表"，列表页照着这个顺序显示 */
void rebuildSortedBillIndex(void)
{
    int i;
    sortedBillCount = billRecordCount;
    for (i = 0; i < billRecordCount; i++) sortedBillIndexList[i] = i;
    qsort(sortedBillIndexList, sortedBillCount, sizeof(int), compareBillByDateDesc);
}


/* =====================================================================
 *  五、周期账单自动入账
 * ===================================================================== */

/* 检查周期账单：本月到期的自动补记一笔 */
void generateDueRecurringBills(void)
{
    int i;
    char todayText[12];
    getTodayDateText(todayText);
    lastRecurringSkipCount = 0;
    for (i = 0; i < recurringRuleCount; i++) {
        RecurringRule* r = &allRecurringRules[i];
        char cursorDate[12];
        int guard = 0;
        if (!r->enabled || r->intervalDays < 1) continue;
        /* 新建的规则没有基准日：把基准日定在今天，第一笔在"一个周期之后"自动入账 */
        if (r->lastGeneratedDate[0] == 0) { copyStringLimited(r->lastGeneratedDate, todayText, 12); continue; }
        copyStringLimited(cursorDate, r->lastGeneratedDate, 12);
        while (guard++ < 400) {
            char nextDate[12];
            addDaysToDateText(cursorDate, r->intervalDays, nextDate);
            if (strcmp(nextDate, todayText) > 0) break;      /* 还没到日子 */
            /* 扣款前先看余额：不够就这一期不入账，基准日也不推进，下次启动再试 */
            if (!canAffordBillRecord(BILL_TYPE_EXPENSE, r->amount, r->accountId, 0)) {
                lastRecurringSkipCount++;
                break;
            }
            addBillRecord(BILL_TYPE_EXPENSE, r->amount, r->primaryCategory, r->secondaryCategory, r->accountId, 0, 0,
                    nextDate, r->name, "周期", r->id);
            copyStringLimited(cursorDate, nextDate, 12);
        }
        copyStringLimited(r->lastGeneratedDate, cursorDate, 12);
    }
}


/* =====================================================================
 *  四、记账表单（分步向导）
 * ===================================================================== */

/* 把表单已填内容拼成一行摘要，显示在每一步上方 */
static void buildBillFormSummary(BillEditForm* f, char* outputText, int capacity)
{
    char a[40];
    if (f->amount > 0) formatMoneyText(f->amount, a);
    else copyStringLimited(a, "未填", 40);

    /* 模板和周期规则没有"日期"这回事（真正入账时取当天），摘要里就不显示 */
    {
        const char* datePart = f->skipDateAndTagSteps ? "" : f->billDate;
        const char* gapPart  = f->skipDateAndTagSteps ? "" : "   ";
        if (f->type == BILL_TYPE_TRANSFER)
            snprintf(outputText, capacity, "转账   %s → %s   ￥%s%s%s",
                    getAccountNameById(f->accountId), getAccountNameById(f->targetAccountId), a, gapPart, datePart);
        else
            snprintf(outputText, capacity, "%s   %s/%s   %s   ￥%s%s%s",
                    getBillTypeName(f->type),
                    f->primaryCategory[0] ? f->primaryCategory : "未选分类",
                    f->secondaryCategory[0] ? f->secondaryCategory : "-",
                    f->accountId ? getAccountNameById(f->accountId) : "未选账户",
                    a, gapPart, datePart);
    }
}

/* 画表单的步骤进度，让用户知道填到第几步 */
static void drawBillFormStepBar(BillEditForm* f, int step, int total, const char* name, const char* title)
{
    char sum[200];
    beginPageFrame(title);
    moveCursorTo(2, 2);
    setTextColor(UI_STRONG);
    printf("第 %d 步 / %d · %s", step, total, name);
    restoreDefaultColor();

    buildBillFormSummary(f, sum, sizeof(sum));
    moveCursorTo(2, 3);
    setTextColor(UI_WEAK);
    printf("%s", sum);
    restoreDefaultColor();
    moveCursorTo(2, 5);
}

/* 交互选择一级分类与二级分类 */
static int chooseBillCategory(int type, char* primaryCategoryName, char* secondaryCategoryName)
{
    int n1 = getPrimaryCategoryCount(type);
    int i, j, sel;

    beginPageFrame(type == BILL_TYPE_INCOME ? "选择收入分类" : "选择支出分类");
    moveCursorTo(2, 2);
    setTextColor(UI_STRONG);
    printf("一级分类");
    restoreDefaultColor();

    for (i = 0; i < n1; i++) {
        int row = 4 + (i / 3) * 2;
        int col = 3 + (i % 3) * 22;
        moveCursorTo(col, row);
        setTextColor(UI_MAIN);
        printf("[%d]", i + 1);
        restoreDefaultColor();
        printf(" %s", getPrimaryCategoryName(type, i));
    }

    moveCursorTo(2, 4 + (n1 + 2) / 3 * 2 + 1);
    sel = askIntegerValue("一级分类编号 (0 取消)", 1);
    if (sel < 1 || sel > n1) return 0;
    copyStringLimited(primaryCategoryName, getPrimaryCategoryName(type, sel - 1), 24);

    {
        int n2 = getSecondaryCategoryCount(type, sel - 1);
        beginPageFrame("选择二级分类");
        moveCursorTo(2, 2);
        setTextColor(UI_STRONG);
        printf("%s · 二级分类", primaryCategoryName);
        restoreDefaultColor();

        if (n2 == 0) {
            secondaryCategoryName[0] = 0;
            return 1;
        }
        for (j = 0; j < n2; j++) {
            int col = 3 + (j % 4) * 16;
            int row = 4 + (j / 4) * 2;
            moveCursorTo(col, row);
            setTextColor(UI_MAIN);
            printf("[%d]", j + 1);
            restoreDefaultColor();
            printf(" %s", getSecondaryCategoryName(type, sel - 1, j));
        }
        moveCursorTo(2, 4 + (n2 + 3) / 4 * 2 + 1);
        {
            int s2 = askIntegerValue("二级分类编号 (0 不指定)", 1);
            if (s2 >= 1 && s2 <= n2) copyStringLimited(secondaryCategoryName, getSecondaryCategoryName(type, sel - 1, s2 - 1), 24);
            else secondaryCategoryName[0] = 0;
        }
    }
    return 1;
}

/* 交互选择账户，回车采用默认账户 */
int chooseAccountByList(const char* label, int defIdx)
{
    int i, sel;

    if (accountRecordCount == 0) {
        char textBuffer[64];
        beginPageFrame("选择账户");
        moveCursorTo(2, 4);
        setTextColor(UI_WARN);
        printf("还没有任何账户");
        restoreDefaultColor();
        moveCursorTo(2, 6);
        setTextColor(UI_WEAK);
        printf("请先到【账户与转账】新建一个账户，再回来操作");
        restoreDefaultColor();
        drawFooterHint("[Enter] 返回");
        readInputLine(textBuffer, sizeof(textBuffer));
        return 0;                 /* 0 表示"没选到账户"，调用方要自己处理 */
    }

    beginPageFrame("选择账户");
    moveCursorTo(2, 2);
    setTextColor(UI_STRONG);
    printf("%s", label);
    restoreDefaultColor();

    for (i = 0; i < accountRecordCount; i++) {
        char balanceValue[40];
        int row = 4 + i;
        Money v = computeAccountBalance(allAccountRecords[i].id);
        formatMoneyText(v, balanceValue);
        moveCursorTo(3, row);
        setTextColor(UI_MAIN);
        printf("[%d]", i + 1);
        restoreDefaultColor();
        printLeftAligned(allAccountRecords[i].name, 16);
        setTextColor(UI_WEAK);
        printf("%s  ", getAccountTypeName(allAccountRecords[i].type));
        restoreDefaultColor();
        setTextColor(v >= 0 ? UI_STRONG : UI_EXPENSE);
        printRightAligned(balanceValue, 14);
        restoreDefaultColor();
    }

    moveCursorTo(2, 4 + accountRecordCount + 2);
    sel = askIntegerValue(label, defIdx + 1);
    if (sel < 1 || sel > accountRecordCount) sel = 1;
    return allAccountRecords[sel - 1].id;
}

/* 记账表单：一步一步问完类型、分类、账户、金额、日期、备注 */
int editBillForm(BillEditForm* f, const char* title)
{
    char textBuffer[128];
    int total = 8;
    int step = 1;

    /* 一个账户都没有时没法记账，直接提示并返回失败 */
    if (accountRecordCount == 0) {
        beginPageFrame(title);
        moveCursorTo(2, 4);
        setTextColor(UI_WARN);
        printf("还没有任何账户，无法记账");
        restoreDefaultColor();
        moveCursorTo(2, 6);
        setTextColor(UI_WEAK);
        printf("请先到【账户与转账】新建一个账户，再回来记账");
        restoreDefaultColor();
        drawFooterHint("[Enter] 返回");
        readInputLine(textBuffer, sizeof(textBuffer));
        return 0;
    }

    /* 第 1 步：类型 */
    if (f->type < 0) {
        beginPageFrame(title);
        moveCursorTo(2, 2);
        setTextColor(UI_STRONG);
        printf("第 1 步 / 8 · 选择类型");
        restoreDefaultColor();

        moveCursorTo(3, 5);
        setTextColor(UI_MAIN); printf("[1]"); restoreDefaultColor();
        printf("  支出    日常花销、房租水电");
        moveCursorTo(3, 7);
        setTextColor(UI_MAIN); printf("[2]"); restoreDefaultColor();
        printf("  收入    工资、奖金、理财");
        moveCursorTo(3, 9);
        setTextColor(UI_MAIN); printf("[3]"); restoreDefaultColor();
        printf("  转账    账户之间互转（可含手续费）");
        moveCursorTo(3, 12);
        setTextColor(UI_WEAK);
        printf("直接回车 = 支出；输入 0 可取消这次记账");
        restoreDefaultColor();

        {
            int c;
            moveCursorTo(2, 14);
            c = askIntegerValue("类型", 1);            /* 修复：先取原始选项，0 才表示取消 */
            if (c == 0) return 0;                      /* 修复：输入 0 真正取消这次记账 */
            if (c < 1 || c > 3) c = 1;
            f->type = c - 1;
        }
    }

    if (f->type == BILL_TYPE_TRANSFER) total = 7;
    if (f->skipDateAndTagSteps) total -= 2;      /* 不问日期、不问标签 */

    /* 第 2 步：分类 */
    if (f->type != BILL_TYPE_TRANSFER) {
        step = 2;
        if (!f->primaryCategory[0]) {
            if (!chooseBillCategory(f->type, f->primaryCategory, f->secondaryCategory)) return 0;
        } else {
            drawBillFormStepBar(f, step, total, "分类", title);
            printf("当前分类：");
            setTextColor(UI_STRONG);
            printf("%s / %s", f->primaryCategory, f->secondaryCategory);
            restoreDefaultColor();
            printf("\n\n");
            moveCursorTo(2, 10);
            askTextField("要重新选择分类吗? [1]是 [0]否", textBuffer, sizeof(textBuffer), "0");
            if (textBuffer[0] == '1') {
                if (!chooseBillCategory(f->type, f->primaryCategory, f->secondaryCategory)) return 0;
            }
        }
        step = 3;
    }

    /* 第 3 步：账户 */
    {
        int s = (f->type == BILL_TYPE_TRANSFER) ? 2 : 3;
        drawBillFormStepBar(f, s, total, "账户", title);
        moveCursorTo(2, 7);
        setTextColor(UI_WEAK);
        printf("当前：");
        restoreDefaultColor();
        printf("%s", f->accountId ? getAccountNameById(f->accountId) : "未选择");
        restoreDefaultColor();
        printf("\n\n");
        moveCursorTo(2, 10);
        askTextField("要更换账户吗? [1]是 [0]否", textBuffer, sizeof(textBuffer), "0");
        if (textBuffer[0] == '1' || !f->accountId || !findAccountById(f->accountId)) {
            if (f->type == BILL_TYPE_TRANSFER) {
                /* 修复：转账至少要有两个账户，只有一个账户时直接取消，避免转给自己 */
                if (accountRecordCount < 2) {
                    moveCursorTo(2, 12);
                    setTextColor(UI_EXPENSE);
                    printf("至少需要两个账户才能转账，已取消。");
                    restoreDefaultColor();
                    return 0;
                }
                f->accountId = chooseAccountByList("转出账户", 0);
                f->targetAccountId = chooseAccountByList("转入账户", 1);
            } else {
                f->accountId = chooseAccountByList("账户", 0);
            }
        }
        /* 修复：转账必须有合法的转入账户；转入=转出或没选时，换一个确实不同的账户，找不到就取消 */
        if (f->type == BILL_TYPE_TRANSFER) {
            if (accountRecordCount < 2) {
                moveCursorTo(2, 12);
                setTextColor(UI_EXPENSE);
                printf("至少需要两个账户才能转账，已取消。");
                restoreDefaultColor();
                return 0;
            }
            if (f->targetAccountId == f->accountId || !findAccountById(f->targetAccountId)) {
                int k;
                f->targetAccountId = 0;
                for (k = 0; k < accountRecordCount; k++)
                    if (allAccountRecords[k].id != f->accountId) {
                        f->targetAccountId = allAccountRecords[k].id;
                        break;
                    }
                if (!f->targetAccountId) {
                    moveCursorTo(2, 12);
                    setTextColor(UI_EXPENSE);
                    printf("转入与转出不能是同一个账户，已取消。");
                    restoreDefaultColor();
                    return 0;
                }
            }
        }
        step = s + 1;
    }

    /* 第 4 步：金额 */
    drawBillFormStepBar(f, step, total, "金额", title);
    f->amount = askMoneyValue("金额（元）", f->amount);
    if (f->amount <= 0.0001) {
        moveCursorTo(2, 12);
        setTextColor(UI_EXPENSE);
        printf("金额必须大于 0，已取消。");
        restoreDefaultColor();
        return 0;
    }
    step++;

    /* 手续费（仅转账） */
    if (f->type == BILL_TYPE_TRANSFER) {
        drawBillFormStepBar(f, step, total, "手续费", title);
        f->transferFee = askMoneyValue("手续费（元）", f->transferFee);
        step++;
    }

    /* 日期：模板和周期规则跳过这一步——它们没有固定日期，用的时候才取当天 */
    if (!f->skipDateAndTagSteps) {
        drawBillFormStepBar(f, step, total, "日期", title);
        /* 修复：默认日期用表单里的原日期，编辑旧账单直接回车不会改成今天 */
        askDateValue("日期 (YYYY-MM-DD，直接回车用默认日期)", f->billDate, f->billDate);
        step++;
    }

    /* 备注 */
    drawBillFormStepBar(f, step, total, "备注", title);
    askTextField("备注", f->noteText, 72, f->noteText[0] ? f->noteText : "");
    step++;

    /* 标签：模板和周期规则没有标签字段，同样跳过 */
    if (!f->skipDateAndTagSteps) {
        drawBillFormStepBar(f, step, total, "标签", title);
        moveCursorTo(2, 7);
        setTextColor(UI_WEAK);
        printf("多个标签用逗号分隔，例如：工作日,加班");
        restoreDefaultColor();
        moveCursorTo(2, 9);
        askTextField("标签", f->tagText, 64, f->tagText[0] ? f->tagText : "");
    }

    /* 确认 */
    {
        char sum[200];
        beginPageFrame(title);
        moveCursorTo(2, 2);
        setTextColor(UI_STRONG);
        printf("最后一步 · 确认保存");
        restoreDefaultColor();

        buildBillFormSummary(f, sum, sizeof(sum));
        moveCursorTo(4, 5);
        setTextColor(UI_WEAK);  printf("类型  "); restoreDefaultColor();
        printf("%s\n", getBillTypeName(f->type));
        moveCursorTo(4, 6);
        setTextColor(UI_WEAK);  printf("分类  "); restoreDefaultColor();
        printf("%s / %s\n", f->primaryCategory[0] ? f->primaryCategory : "-", f->secondaryCategory[0] ? f->secondaryCategory : "-");
        moveCursorTo(4, 7);
        setTextColor(UI_WEAK);  printf("账户  "); restoreDefaultColor();
        if (f->type == BILL_TYPE_TRANSFER) printf("%s → %s\n", getAccountNameById(f->accountId), getAccountNameById(f->targetAccountId));
        else printf("%s\n", getAccountNameById(f->accountId));
        moveCursorTo(4, 8);
        setTextColor(UI_WEAK);  printf("金额  "); restoreDefaultColor();
        setTextColor(f->type == BILL_TYPE_INCOME ? UI_INCOME : UI_EXPENSE);
        printf("￥%.2f", f->amount);
        restoreDefaultColor();
        printf("\n");
        {
            int row = 9;
            if (!f->skipDateAndTagSteps) {
                moveCursorTo(4, row++);
                setTextColor(UI_WEAK);  printf("日期  "); restoreDefaultColor();
                printf("%s\n", f->billDate);
            }
            moveCursorTo(4, row++);
            setTextColor(UI_WEAK);  printf("备注  "); restoreDefaultColor();
            printf("%s\n", f->noteText[0] ? f->noteText : "-");
            if (!f->skipDateAndTagSteps) {
                moveCursorTo(4, row++);
                setTextColor(UI_WEAK);  printf("标签  "); restoreDefaultColor();
                printf("%s\n", f->tagText[0] ? f->tagText : "-");
            } else {
                moveCursorTo(4, row + 1);
                setTextColor(UI_WEAK);
                printf("日期与标签在真正入账时自动填写（日期取当天）");
                restoreDefaultColor();
            }
        }

        moveCursorTo(2, 15);
        return askYesNo("确认保存?");
    }
}


/* =====================================================================
 *  六、页面：记一笔
 * ===================================================================== */

/* 页面：记一笔（手工录入或从常用模板一键入账） */
void showRecordEntryPage(void)
{
    BillEditForm f;
    char textBuffer[64];

    memset(&f, 0, sizeof(f));
    f.type = -1;
    f.accountId = accountRecordCount ? allAccountRecords[0].id : 0;
    f.targetAccountId = accountRecordCount > 1 ? allAccountRecords[1].id : 0;
    getTodayDateText(f.billDate);

    /* 先问：模板还是手工 */
    beginPageFrame("记一笔");
    moveCursorTo(2, 3);
    setTextColor(UI_STRONG);
    printf("选择记账方式");
    restoreDefaultColor();
    moveCursorTo(4, 5);
    setTextColor(UI_MAIN); printf("[1]"); restoreDefaultColor();
    printf(" 手工记一笔");
    moveCursorTo(4, 7);
    setTextColor(UI_MAIN); printf("[2]"); restoreDefaultColor();
    printf(" 用常用模板（快速入账）");
    moveCursorTo(4, 9);
    setTextColor(UI_MAIN); printf("[0]"); restoreDefaultColor();
    printf(" 返回");

    moveCursorTo(2, 12);
    setTextColor(UI_WEAK);
    printf("提示：记一笔会依次询问类型、分类、账户、金额、日期、备注与标签。");
    restoreDefaultColor();
    moveCursorTo(2, 13);
    printf("      方括号里是默认值，直接回车即可采用。");
    restoreDefaultColor();

    moveCursorTo(2, 15);

    {
        int c = askIntegerValue("请选择", 1);
        if (c == 0) return;
        if (c == 2) {
            int i;
            printf("\n");
            if (templateCount == 0) {
                setTextColor(UI_WARN);
                printf("  还没有模板，可到【记账模板】创建\n");
                restoreDefaultColor();
                drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
                return;
            }
            for (i = 0; i < templateCount; i++) {
                char amountValue[40];
                formatMoneyText(allTemplates[i].amount, amountValue);
                printf("  [%d] ", i + 1);
                printLeftAligned(allTemplates[i].name, 14);
                setTextColor(UI_EXPENSE);
                printf("%10s", amountValue);
                restoreDefaultColor();
                printf(" 元   %s/%s\n", allTemplates[i].primaryCategory, allTemplates[i].secondaryCategory);
            }
            printf("  [0] 返回\n\n");
            i = askIntegerValue("选择模板", 1);
            if (i < 1 || i > templateCount) return;
            {
                QuickTemplate* t = &allTemplates[i - 1];
                int templateAccountId = resolveAccountIdOrDefault(t->accountId);
                int id;
                if (accountRecordCount == 0) {
                    showCenterToast("还没有账户，请先到【账户与转账】新建");
                    drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
                    return;
                }
                if (!canAffordBillRecord(t->type, t->amount, templateAccountId, 0)) {
                    showCenterToast("账户余额不足，未入账");
                    drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
                    return;
                }
                id = addBillRecord(t->type, t->amount, t->primaryCategory, t->secondaryCategory, t->accountId, 0, 0,
                                 f.billDate, t->noteText, "模板", 0);
                t->isTemplateEnabled++;
                saveAllDataToFile();
                autoBackupIfDataChanged();
                showCenterToast(id ? "已按模板入账" : "入账失败，记录已满");
            }
            drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
            return;
        }
    }

    /* 手工表单 */
    clearScreen();
    if (!editBillForm(&f, "手工记一笔")) {
        drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
        return;
    }
    if (!canAffordBillRecord(f.type, f.amount, f.accountId, f.transferFee)) {
        showCenterToast("账户余额不足，这笔没有记");
        drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
        return;
    }
    addBillRecord(f.type, f.amount, f.primaryCategory, f.secondaryCategory, f.accountId, f.targetAccountId, f.transferFee,
            f.billDate, f.noteText, f.tagText, 0);
    saveAllDataToFile();
    autoBackupIfDataChanged();
    showCenterToast("记账成功");
    drawFooterHint("[Enter] 返回"); readInputLine(textBuffer, sizeof(textBuffer));
}


/* =====================================================================
 *  四、账单筛选（类型/月份/标签/关键字/工作日）
 * ===================================================================== */

/* 判断标签串里有没有某个标签（逗号分隔） */
static int billHasTag(const char* tagText, const char* tag)
{
    char textBuffer[64];
    char* p;
    char* q;
    if (!tag[0]) return 1;
    if (!tagText[0]) return 0;
    copyStringLimited(textBuffer, tagText, 64);
    p = textBuffer;
    while (p && *p) {
        q = strchr(p, ',');
        if (q) *q = 0;
        if (!strcmp(trimWhitespace(p), tag)) return 1;
        if (!q) break;
        p = q + 1;
    }
    return 0;
}

/* 按当前筛选条件判断这条账单要不要显示 */
static int billMatchesFilter(BillRecord* b)
{
    if (filterBillType >= 0 && b->type != filterBillType) return 0;
    if (!filterIgnoreMonth && strncmp(b->billDate, filterMonthText, 7) != 0) return 0;
    if (filterTagText[0] && !billHasTag(b->tagText, filterTagText)) return 0;
    if (filterWeekdayOnly == 1 && isWeekendDate(b->billDate)) return 0;
    if (filterWeekdayOnly == 2 && !isWeekendDate(b->billDate)) return 0;
    if (filterKeywordText[0]) {
        if (!strstr(b->noteText, filterKeywordText) && !strstr(b->primaryCategory, filterKeywordText) &&
            !strstr(b->secondaryCategory, filterKeywordText) && !strstr(b->tagText, filterKeywordText)) return 0;
    }
    return 1;
}

/* 挑出所有符合筛选条件的账单，返回条数 */
static int collectFilteredBillIndex(int* idx)
{
    int i, n = 0;
    rebuildSortedBillIndex();
    for (i = 0; i < sortedBillCount; i++)
        if (billMatchesFilter(&allBillRecords[sortedBillIndexList[i]])) idx[n++] = sortedBillIndexList[i];
    return n;
}


/* =====================================================================
 *  七、页面：流水明细
 * ===================================================================== */

/* 页面：流水明细（筛选、翻页、编辑、删除） */
void showBillListPage(void)
{
    static int page = 0;
    int idx[MAX_BILL_RECORD_COUNT];
    int n, i;
    int per = 18;
    char textBuffer[200];
    const char* tn[4] = { "全部", "支出", "收入", "转账" };

    if (filterMonthText[0] == 0) getCurrentMonthText(filterMonthText);

    for (;;) {
        char m1[40], m2[40], m3[40];
        Money si = 0, so = 0;
        n = collectFilteredBillIndex(idx);
        for (i = 0; i < n; i++) {
            if (allBillRecords[idx[i]].type == BILL_TYPE_INCOME) si += allBillRecords[idx[i]].amount;
            else if (allBillRecords[idx[i]].type == BILL_TYPE_EXPENSE) so += allBillRecords[idx[i]].amount;
        }
        if (page > (n - 1) / per) page = (n - 1) / per;
        if (page < 0) page = 0;

        beginPageFrame("流水明细");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("筛选：");
        restoreDefaultColor();
        setTextColor(UI_WARN);
        printf("%s", filterIgnoreMonth ? "全部月份" : filterMonthText);
        restoreDefaultColor();
        printf(" · %s", tn[filterBillType + 1]);
        if (filterTagText[0]) printf(" · 标签[%s]", filterTagText);
        if (filterKeywordText[0]) printf(" · 搜索[%s]", filterKeywordText);
        if (filterWeekdayOnly == 1) printf(" · 工作日");
        if (filterWeekdayOnly == 2) printf(" · 周末");
        formatMoneyText(si, m1);
        formatMoneyText(so, m2);
        formatMoneyText(si - so, m3);
        printf("      收入 ");
        setTextColor(UI_INCOME); printf("%s", m1);
        restoreDefaultColor();
        printf("   支出 ");
        setTextColor(UI_EXPENSE); printf("%s", m2);
        restoreDefaultColor();
        printf("   结余 ");
        setTextColor(UI_MAIN); printf("%s", m3);
        restoreDefaultColor();

        /* 表头 */
        moveCursorTo(2, 4);
        setTextColor(UI_WEAK);
        printf("%-5s%-12s%-6s%-18s%-14s%-28s%12s", "序号", "日期", "类型", "分类", "账户", "备注 / 标签", "金额");
        restoreDefaultColor();
        moveCursorTo(2, 5);
        setTextColor(UI_WEAK);
        drawHorizontalLine(94, '-');
        restoreDefaultColor();

        for (i = 0; i < per; i++) {
            int k = page * per + i;
            BillRecord* b;
            char amountValue[40];
            if (k >= n) break;
            b = &allBillRecords[idx[k]];
            moveCursorTo(2, 6 + i);
            setTextColor(UI_WEAK);
            printf("%-5d", k + 1);
            restoreDefaultColor();
            printf("%-12s", b->billDate);
            setTextColor(b->type == BILL_TYPE_INCOME ? UI_INCOME : (b->type == BILL_TYPE_TRANSFER ? UI_MAIN : UI_EXPENSE));
            printf("%-6s", getBillTypeName(b->type));
            restoreDefaultColor();
            {
                char cat[64];
                sprintf(cat, "%s%s%s", b->primaryCategory, b->secondaryCategory[0] ? "/" : "", b->secondaryCategory);
                printLeftAligned(cat, 18);
            }
            printLeftAligned(b->type == BILL_TYPE_TRANSFER ? getAccountNameById(b->targetAccountId) : getAccountNameById(b->accountId), 14);
            printLeftAligned(b->noteText[0] ? b->noteText : (b->tagText[0] ? b->tagText : "-"), 28);
            formatMoneyText(b->amount, amountValue);
            setTextColor(b->type == BILL_TYPE_INCOME ? UI_INCOME : UI_EXPENSE);
            printRightAligned(b->type == BILL_TYPE_INCOME ? amountValue : prefixMinusSign(amountValue), 12);
            restoreDefaultColor();
        }
        if (n == 0) {
            moveCursorTo(2, 8);
            setTextColor(UI_WEAK);
            printf("没有符合当前筛选条件的记录");
            restoreDefaultColor();
        }

        moveCursorTo(2, screenRowCount - 5);
        setTextColor(UI_WEAK);
        sprintf(textBuffer, "共 %d 条 · 第 %d/%d 页 · 合计收入 %s 支出 %s", n, page + 1, (n - 1) / per + 1, m1, m2);
        printf("%s", textBuffer);
        restoreDefaultColor();

        drawFooterHint("[n]下一页 [p]上一页 [m]月份 [t]类型 [g]标签 [w]工作日 [k]搜索 [c]清空 [e]编辑 [d]删除 [q]返回");
        {
            char cmd[32];
            moveCursorTo(0, screenRowCount - 2);
            setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();
            readInputLine(cmd, sizeof(cmd));
            if (cmd[0] == 0) continue;
            switch (cmd[0]) {
            case 'n': if ((page + 1) * per < n) page++; break;
            case 'p': if (page > 0) page--; break;
            case 'm':
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  月份 (如 2026-12，回车=本月): ");
                readInputLine(cmd, sizeof(cmd));
                if (cmd[0]) { copyStringLimited(filterMonthText, cmd, 8); filterIgnoreMonth = 0; }
                else getCurrentMonthText(filterMonthText);
                page = 0;
                break;
            case 't': {
                int c;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  类型 [0]全部 [1]支出 [2]收入 [3]转账: ");
                readInputLine(cmd, sizeof(cmd));
                c = cmd[0] ? atoi(cmd) : 0;
                if (c < 0 || c > 3) c = 0;
                filterBillType = c - 1;
                page = 0;
                break;
            }
            case 'g': {
                int j, cnt = 0;
                char tagText[16][24];
                /* 收集标签 */
                for (i = 0; i < billRecordCount && cnt < 16; i++) {
                    char tb[64];
                    char* p;
                    if (!allBillRecords[i].tagText[0]) continue;
                    copyStringLimited(tb, allBillRecords[i].tagText, 64);
                    p = tb;
                    while (p && *p && cnt < 16) {
                        char* q = strchr(p, ',');
                        int dup = 0;
                        if (q) *q = 0;
                        p = trimWhitespace(p);
                        if (*p) {
                            for (j = 0; j < cnt; j++) if (!strcmp(tagText[j], p)) { dup = 1; break; }
                            if (!dup) copyStringLimited(tagText[cnt++], p, 24);
                        }
                        if (!q) break;
                        p = q + 1;
                    }
                }
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  标签: ");
                for (j = 0; j < cnt; j++) printf("[%d]%s ", j + 1, tagText[j]);
                printf("[0]不限 : ");
                readInputLine(cmd, sizeof(cmd));
                j = cmd[0] ? atoi(cmd) : 0;
                if (j >= 1 && j <= cnt) copyStringLimited(filterTagText, tagText[j - 1], 24);
                else filterTagText[0] = 0;
                page = 0;
                break;
            }
            case 'w':
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  [0]不限 [1]仅工作日 [2]仅周末: ");
                readInputLine(cmd, sizeof(cmd));
                filterWeekdayOnly = cmd[0] ? atoi(cmd) : 0;
                if (filterWeekdayOnly < 0 || filterWeekdayOnly > 2) filterWeekdayOnly = 0;
                page = 0;
                break;
            case 'k':
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  搜索关键字: ");
                readInputLine(cmd, sizeof(cmd));
                copyStringLimited(filterKeywordText, cmd, 64);
                page = 0;
                break;
            case 'c':
                filterBillType = -1; filterIgnoreMonth = 0; filterTagText[0] = 0; filterKeywordText[0] = 0; filterWeekdayOnly = 0;
                getCurrentMonthText(filterMonthText);
                page = 0;
                break;
            case 'e': {
                int sel;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  要编辑第几条 (0 取消): ");
                readInputLine(cmd, sizeof(cmd));
                sel = atoi(cmd);
                if (sel >= 1 && sel <= n) {
                    BillRecord* b = &allBillRecords[idx[sel - 1]];
                    BillEditForm f;
                    memset(&f, 0, sizeof(f));
                    f.type = b->type;
                    f.amount = b->amount;
                    copyStringLimited(f.primaryCategory, b->primaryCategory, 24);
                    copyStringLimited(f.secondaryCategory, b->secondaryCategory, 24);
                    f.accountId = b->accountId;
                    f.targetAccountId = b->targetAccountId;
                    f.transferFee = b->transferFee;
                    copyStringLimited(f.billDate, b->billDate, 12);
                    copyStringLimited(f.noteText, b->noteText, 72);
                    copyStringLimited(f.tagText, b->tagText, 64);
                    clearScreen();
                    if (editBillForm(&f, "编辑记录")) {
                        /* 改完之后可能变成一笔更大的支出：先把原账单从余额里"还回去"再判断 */
                        Money availableAmount = computeAccountBalance(f.accountId);
                        if (b->accountId == f.accountId) {
                            if (b->type == BILL_TYPE_EXPENSE) availableAmount += b->amount;
                            else if (b->type == BILL_TYPE_TRANSFER) availableAmount += b->amount + b->transferFee;
                        }
                        if (!isAmountAffordable(f.type, f.amount, f.transferFee, availableAmount)) {
                            showCenterToast("账户余额不足，修改未保存");
                            break;
                        }
                        b->type = f.type;
                        b->amount = f.amount;
                        copyStringLimited(b->primaryCategory, f.primaryCategory, 24);
                        copyStringLimited(b->secondaryCategory, f.secondaryCategory, 24);
                        b->accountId = f.accountId;
                        b->targetAccountId = f.targetAccountId;
                        b->transferFee = f.transferFee;
                        copyStringLimited(b->billDate, f.billDate, 12);
                        copyStringLimited(b->noteText, f.noteText, 72);
                        copyStringLimited(b->tagText, f.tagText, 64);
                        saveAllDataToFile();
                        autoBackupIfDataChanged();
                    }
                }
                break;
            }
            case 'd': {
                int sel;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> x"残留，再打印子提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  要删除第几条 (0 取消): ");
                readInputLine(cmd, sizeof(cmd));
                sel = atoi(cmd);
                if (sel >= 1 && sel <= n) {
                    clearConsoleRow(screenRowCount - 2);   /* 修复：确认提示比上一个提示短，先清整行避免旧字残留 */
                    moveCursorTo(0, screenRowCount - 2);
                    printf("  确认删除第 %d 条? (y/N): ", sel);
                    readInputLine(cmd, sizeof(cmd));
                    if (cmd[0] == 'y' || cmd[0] == 'Y') {
                        deleteBillRecordAt(idx[sel - 1]);
                        saveAllDataToFile();
                        autoBackupIfDataChanged();
                    }
                }
                break;
            }
            case 'q':
                return;
            default:
                break;
            }
        }
    }
}


/* =====================================================================
 *  八、页面：账户与转账
 * ===================================================================== */

/* 页面：账户与转账（新建、改名、改初始余额、转账） */
void showAccountManagePage(void)
{
    char cmd[64];

    for (;;) {
        int i;
        char tot[40];
        beginPageFrame("账户管理");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("现金 / 银行卡 / 电子钱包，支持账户间转账");
        restoreDefaultColor();
        formatMoneyText(computeTotalAssets(), tot);
        moveCursorTo(74, 2);
        setTextColor(UI_WEAK); printf("总资产 ");
        restoreDefaultColor();
        setTextColor(UI_STRONG); printf("￥ %s", tot);
        restoreDefaultColor();
        /* 下面各账户的"当前余额"是可用余额，已经扣掉了存进储蓄目标的钱，
           所以这里把锁住的部分单独标出来，说明总资产为什么比余额合计多 */
        if (computeTotalLockedAmount() > 0.005) {
            char lockedText[40];
            formatMoneyText(computeTotalLockedAmount(), lockedText);
            moveCursorTo(74, 3);
            setTextColor(UI_WEAK); printf("其中储蓄锁定 ");
            restoreDefaultColor();
            setTextColor(UI_MAIN); printf("￥ %s", lockedText);
            restoreDefaultColor();
        }

        moveCursorTo(2, 4);
        setTextColor(UI_WEAK);
        printf("%-5s%-16s%-12s%16s%12s", "序号", "账户名称", "类型", "当前余额", "本月变动");
        restoreDefaultColor();
        moveCursorTo(2, 5);
        setTextColor(UI_WEAK); drawHorizontalLine(90, '-'); restoreDefaultColor();

        for (i = 0; i < accountRecordCount; i++) {
            char balanceValue[40], chg[40];
            Money b = computeAccountBalance(allAccountRecords[i].id);
            char yearMonthText[8];
            Money c = 0;
            int k;
            getCurrentMonthText(yearMonthText);
            for (k = 0; k < billRecordCount; k++) {
                BillRecord* bl = &allBillRecords[k];
                if (strncmp(bl->billDate, yearMonthText, 7)) continue;
                if (bl->type == BILL_TYPE_INCOME && bl->accountId == allAccountRecords[i].id) c += bl->amount;
                else if (bl->type == BILL_TYPE_EXPENSE && bl->accountId == allAccountRecords[i].id) c -= bl->amount;
                else if (bl->type == BILL_TYPE_TRANSFER && bl->accountId == allAccountRecords[i].id) c -= bl->amount + bl->transferFee;
                else if (bl->type == BILL_TYPE_TRANSFER && bl->targetAccountId == allAccountRecords[i].id) c += bl->amount;
            }
            formatMoneyText(b, balanceValue);
            formatMoneyText(c, chg);
            moveCursorTo(2, 6 + i);
            setTextColor(UI_WEAK); printf("%-5d", i + 1);
            restoreDefaultColor();
            printf("%-16s", allAccountRecords[i].name);
            setTextColor(UI_WEAK); printf("%-12s", getAccountTypeName(allAccountRecords[i].type)); restoreDefaultColor();
            setTextColor(b >= 0 ? UI_STRONG : UI_EXPENSE);
            printRightAligned(balanceValue, 16);
            restoreDefaultColor();
            setTextColor(c >= 0 ? UI_INCOME : UI_EXPENSE);
            printRightAligned(chg, 12);
            restoreDefaultColor();
        }

        drawFooterHint("[n]新建 [r]改名 [d]删除 [t]转账 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        switch (cmd[0]) {
        case 'n':
            if (accountRecordCount >= MAX_ACCOUNT_COUNT) { showCenterToast("账户数量已达上限"); break; }
            {
                char name[40], t[8], balanceText[32];   /* 修复：初始余额改用独立缓冲区，原来 t+8 越界 */
                Money init;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> n"再打印提示，避免旧字残留 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  账户名称: ");
                readInputLine(name, sizeof(name));
                if (!name[0]) break;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉上一个提示，再打印类型提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  类型 [0]现金 [1]银行卡 [2]电子钱包: ");
                readInputLine(t, sizeof(t));
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉较长的类型提示残留，初始余额提示更短，否则会露出"金 [1]银行卡..."尾巴 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  初始余额: ");
                readInputLine(balanceText, sizeof(balanceText));
                init = parseMoneyText(balanceText);
                addAccount(name, t[0] ? atoi(t) : 2, init);
                saveAllDataToFile();
                showCenterToast("账户已创建");
                break;
            }
        case 'r':
            {
                int i = askIntegerValue("要改名第几个账户 (0 取消)", 0);
                char name[40];
                if (i < 1 || i > accountRecordCount) break;
                clearConsoleRow(screenRowCount - 2);   /* 修复：清掉"命令> r"残留，再打印新名称提示 */
                moveCursorTo(0, screenRowCount - 2);
                printf("  新名称: ");
                readInputLine(name, sizeof(name));
                if (name[0]) { copyStringLimited(allAccountRecords[i - 1].name, name, 24); saveAllDataToFile(); }
                break;
            }
        /* 初始余额一经设置不再改动：想改只能删掉账户重建，所以这里没有"改初始余额"命令 */
        case 'd':
            {
                int i = askIntegerValue("要删除第几个账户 (0 取消)", 0);
                if (i < 1 || i > accountRecordCount) break;
                {
                    int id = allAccountRecords[i - 1].id;
                    int k, used = 0;
                    for (k = 0; k < billRecordCount; k++)
                        if (allBillRecords[k].accountId == id || allBillRecords[k].targetAccountId == id) { used = 1; break; }
                    if (used) { showCenterToast("该账户已有流水，不能删除"); break; }
                    /* 修复：还锁在储蓄目标里的钱不能跟着账户一起消失，有锁定金额就拒绝删除 */
                    if (computeLockedAmountByAccount(id) > 0.005) { showCenterToast("该账户有储蓄目标锁定的钱，不能删除"); break; }
                    /* 修复：被模板引用时删掉会静默改扣第一个账户，这里拒绝删除 */
                    used = 0;
                    for (k = 0; k < templateCount; k++)
                        if (allTemplates[k].accountId == id) { used = 1; break; }
                    if (used) { showCenterToast("该账户被记账模板引用，不能删除"); break; }
                    /* 修复：被周期账单引用时同样拒绝删除 */
                    used = 0;
                    for (k = 0; k < recurringRuleCount; k++)
                        if (allRecurringRules[k].accountId == id) { used = 1; break; }
                    if (used) { showCenterToast("该账户被周期账单引用，不能删除"); break; }
                    if (!askYesNo("确认删除该账户?")) break;
                    for (k = i - 1; k < accountRecordCount - 1; k++) allAccountRecords[k] = allAccountRecords[k + 1];
                    accountRecordCount--;
                    saveAllDataToFile();
                }
                break;
            }
        case 't':
            {
                int from, to;
                Money amountValue, transferFee;
                char d[12], noteText[72];
                printf("\n");
                from = chooseAccountByList("转出账户", 0);
                if (from == 0) { showCenterToast("还没有账户，请先新建账户"); break; }
                printf("\n");
                to = chooseAccountByList("转入账户", accountRecordCount > 1 ? 1 : 0);
                if (to == 0) { showCenterToast("还没有账户，请先新建账户"); break; }
                if (from == to) { showCenterToast("转入转出不能是同一个账户"); break; }
                amountValue = askMoneyValue("转账金额", 0);
                if (amountValue <= 0) { showCenterToast("金额必须大于 0"); break; }
                transferFee = askMoneyValue("手续费", 0);
                if (!canAffordBillRecord(BILL_TYPE_TRANSFER, amountValue, from, transferFee)) {
                    showCenterToast("转出账户余额不足，转账已取消");
                    break;
                }
                askDateValue("日期", d, NULL);         /* 修复：新增参数，NULL 表示默认今天 */
                askTextField("备注", noteText, 72, "账户互转");
                addBillRecord(BILL_TYPE_TRANSFER, amountValue, "", "", from, to, transferFee, d, noteText, "", 0);
                saveAllDataToFile();
                autoBackupIfDataChanged();
                showCenterToast("转账完成");
                break;
            }
        case 'q':
            return;
        default:
            break;
        }
    }
}


/* =====================================================================
 *  十二、页面：记账模板
 * ===================================================================== */

/* 页面：记账模板（常用条目一键入账） */
void showTemplateManagePage(void)
{
    char cmd[64];
    for (;;) {
        int i;
        beginPageFrame("记账模板");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("把常买的东西存成模板，从此一键入账");
        restoreDefaultColor();

        moveCursorTo(2, 4);
        setTextColor(UI_WEAK);
        printf("%-5s%-16s%-18s%12s%21s", "序号", "模板名称", "分类", "金额", "账户");
        restoreDefaultColor();
        moveCursorTo(2, 5);
        setTextColor(UI_WEAK); drawHorizontalLine(88, '-'); restoreDefaultColor();

        for (i = 0; i < templateCount; i++) {
            char amountValue[40], cat[64];
            formatMoneyText(allTemplates[i].amount, amountValue);
            sprintf(cat, "%s/%s", allTemplates[i].primaryCategory, allTemplates[i].secondaryCategory);
            moveCursorTo(2, 6 + i);
            setTextColor(UI_WEAK); printf("%-5d", i + 1); restoreDefaultColor();
            printf("%-16s", allTemplates[i].name);
            printLeftAligned(cat, 18);
            setTextColor(UI_EXPENSE); printRightAligned(amountValue, 12); restoreDefaultColor();
            printf("%22s", getAccountNameById(allTemplates[i].accountId));
        }
        if (templateCount == 0) {
            moveCursorTo(2, 8);
            setTextColor(UI_WEAK); printf("还没有模板，按 n 新建"); restoreDefaultColor();
        }

        drawFooterHint("[1-9]一键入账 [n]新建 [d]删除 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        if (cmd[0] >= '1' && cmd[0] <= '9') {
            int k = cmd[0] - '1';
            if (k < templateCount) {
                QuickTemplate* t = &allTemplates[k];
                char today[12];
                int templateAccountId = resolveAccountIdOrDefault(t->accountId);
                if (accountRecordCount == 0) {
                    showCenterToast("还没有账户，请先到【账户与转账】新建");
                    continue;
                }
                if (!canAffordBillRecord(t->type, t->amount, templateAccountId, 0)) {
                    showCenterToast("账户余额不足，未入账");
                    continue;
                }
                /* 日期取"用模板的这一天"，不是建模板那天 */
                getTodayDateText(today);
                addBillRecord(t->type, t->amount, t->primaryCategory, t->secondaryCategory, t->accountId, 0, 0, today, t->noteText, "模板", 0);
                t->isTemplateEnabled++;
                saveAllDataToFile();
                autoBackupIfDataChanged();
                showCenterToast("已入账，记到今天");
            }
        } else if (cmd[0] == 'n') {
            char name[40];
            BillEditForm f;
            memset(&f, 0, sizeof(f));
            f.type = BILL_TYPE_EXPENSE;
            f.accountId = accountRecordCount ? allAccountRecords[0].id : 0;
            f.skipDateAndTagSteps = 1;          /* 模板不问日期和标签 */
            clearScreen();
            moveCursorTo(0, screenRowCount - 2);
            printf("  模板名称（如：早餐）: ");
            readInputLine(name, sizeof(name));
            if (!name[0]) continue;
            if (!editBillForm(&f, "新建模板")) continue;
            if (templateCount < MAX_TEMPLATE_COUNT) {
                QuickTemplate* t = &allTemplates[templateCount++];
                memset(t, 0, sizeof(QuickTemplate));
                t->id = nextTemplateId++;
                copyStringLimited(t->name, name, 32);
                t->type = f.type;
                t->amount = f.amount;
                copyStringLimited(t->primaryCategory, f.primaryCategory, 24);
                copyStringLimited(t->secondaryCategory, f.secondaryCategory, 24);
                t->accountId = f.accountId;
                copyStringLimited(t->noteText, f.noteText, 72);
                saveAllDataToFile();
                showCenterToast("模板已保存");
            }
        } else if (cmd[0] == 'd') {
            int k = askIntegerValue("要删除第几个模板 (0 取消)", 0);
            if (k >= 1 && k <= templateCount) {
                int j;
                for (j = k - 1; j < templateCount - 1; j++) allTemplates[j] = allTemplates[j + 1];
                templateCount--;
                saveAllDataToFile();
            }
        } else if (cmd[0] == 'q') return;
    }
}


/* =====================================================================
 *  十三、页面：周期账单
 * ===================================================================== */

/* 页面：周期账单（房租、订阅按月自动入账） */
void showRecurringBillPage(void)
{
    char cmd[64];
    for (;;) {
        int i;
        beginPageFrame("周期账单");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK);
        printf("房租、订阅这类固定支出，程序启动时自动补账");
        restoreDefaultColor();

        moveCursorTo(2, 4);
        setTextColor(UI_WEAK);
        printf("%-5s%-16s%-18s%12s", "序号", "名称", "分类", "金额");
        printLeftAligned("周期", 10);
        printLeftAligned("状态", 8);
        restoreDefaultColor();
        moveCursorTo(2, 5);
        setTextColor(UI_WEAK); drawHorizontalLine(86, '-'); restoreDefaultColor();

        for (i = 0; i < recurringRuleCount; i++) {
            char amountValue[40], cat[64], intervalText[24];
            formatMoneyText(allRecurringRules[i].amount, amountValue);
            sprintf(cat, "%s/%s", allRecurringRules[i].primaryCategory, allRecurringRules[i].secondaryCategory);
            sprintf(intervalText, "每 %d 天", allRecurringRules[i].intervalDays);
            moveCursorTo(2, 6 + i);
            setTextColor(UI_WEAK); printf("%-4d", i + 1); restoreDefaultColor();
            printf("%-16s", allRecurringRules[i].name);
            printLeftAligned(cat, 18);
            setTextColor(UI_EXPENSE); printRightAligned(amountValue, 12); restoreDefaultColor();
            printLeftAligned(intervalText, 10);
            setTextColor(allRecurringRules[i].enabled ? UI_INCOME : UI_WEAK);
            printf("%10s", allRecurringRules[i].enabled ? "启用" : "停用");
            restoreDefaultColor();
        }
        if (recurringRuleCount == 0) {
            moveCursorTo(2, 8);
            setTextColor(UI_WEAK); printf("还没有周期账单，按 n 新建"); restoreDefaultColor();
        }

        drawFooterHint("[n]新建 [e]启用/停用 [d]删除 [r]立即补账 [q]返回");
        moveCursorTo(2, 3);
        setTextColor(UI_WEAK);
        printf("每条规则按「周期天数」自动补账；扣款前会检查账户余额，余额不足则这一期先不入账");
        restoreDefaultColor();
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        if (cmd[0] == 'n') {
            char name[40];
            BillEditForm f;
            memset(&f, 0, sizeof(f));
            f.type = BILL_TYPE_EXPENSE;
            f.accountId = accountRecordCount ? allAccountRecords[0].id : 0;
            f.skipDateAndTagSteps = 1;          /* 周期规则不问日期和标签：入账日期由"周期天数"推算 */
            clearScreen();
            moveCursorTo(0, screenRowCount - 2);
            printf("  账单名称（如：房租）: ");
            readInputLine(name, sizeof(name));
            if (!name[0]) continue;
            if (!editBillForm(&f, "新建周期账单")) continue;
            if (recurringRuleCount < MAX_RECURRING_COUNT) {
                RecurringRule* r = &allRecurringRules[recurringRuleCount++];
                char todayText[12];
                int intervalDays;
                memset(r, 0, sizeof(RecurringRule));
                /* 周期以"天"为单位：每多少天自动入账一次 */
                intervalDays = askIntegerValue("周期：每多少天自动入账一次", 30);
                if (intervalDays < 1) intervalDays = 1;
                r->id = nextRecurringId++;
                copyStringLimited(r->name, name, 32);
                r->amount = f.amount;
                copyStringLimited(r->primaryCategory, f.primaryCategory, 24);
                copyStringLimited(r->secondaryCategory, f.secondaryCategory, 24);
                r->accountId = f.accountId;
                r->intervalDays = intervalDays;
                r->enabled = 1;
                /* 基准日定在今天，第一笔在"一个周期之后"自动入账 */
                getTodayDateText(todayText);
                copyStringLimited(r->lastGeneratedDate, todayText, 12);
                saveAllDataToFile();
                showCenterToast("周期账单已创建，到日子自动入账");
            }
        } else if (cmd[0] == 'e') {
            int k = askIntegerValue("第几个 (0 取消)", 0);
            if (k >= 1 && k <= recurringRuleCount) {
                allRecurringRules[k - 1].enabled = !allRecurringRules[k - 1].enabled;
                saveAllDataToFile();
            }
        } else if (cmd[0] == 'd') {
            int k = askIntegerValue("要删除第几个 (0 取消)", 0);
            if (k >= 1 && k <= recurringRuleCount) {
                int j;
                for (j = k - 1; j < recurringRuleCount - 1; j++) allRecurringRules[j] = allRecurringRules[j + 1];
                recurringRuleCount--;
                saveAllDataToFile();
            }
        } else if (cmd[0] == 'r') {
            int before = billRecordCount;
            generateDueRecurringBills();
            saveAllDataToFile();
            {
                char msg[120];
                if (lastRecurringSkipCount > 0)
                    snprintf(msg, sizeof(msg), "补账 %d 条，余额不足跳过 %d 条", billRecordCount - before, lastRecurringSkipCount);
                else
                    snprintf(msg, sizeof(msg), "补账完成，新增 %d 条", billRecordCount - before);
                showCenterToast(msg);
            }
        } else if (cmd[0] == 'q') return;
    }
}
