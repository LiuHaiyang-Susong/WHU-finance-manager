/* =====================================================================
 *  stat.cpp  ——  stat 模块：统计报表与图表绘制
 *  ---------------------------------------------------------------------
 *  负责人：成员 B
 *  职责  ：按月/按分类汇总、年度汇总、预算读取、消费健康评分，
 *          控制台环形图与柱状图、EasyX 图形视图，以及"概览 / 统计 / 预算"三个页面。
 *  依赖  ：common.h（类型与工具）、core.h（借用账户与账单数据）
 * ===================================================================== */

/* 四个模块的头文件统一包含：页面会跨模块调用，写全避免漏声明 */
#include "common.h"
#include "core.h"
#include "stat.h"
#include "data.h"
#include "ui.h"

#ifdef USE_EASYX
#include <graphics.h>       /* 只有定义了 USE_EASYX 才需要 EasyX，默认不依赖 */
#endif

/* =====================================================================
 *  零、图表配色
 *      为了界面干净，图表只用 3 种颜色循环：
 *      青（主色）、绿（收入）、黄（预警），相邻扇区/柱条不会同色。
 * ===================================================================== */
const WORD pieChartTextColors[3] = { UI_MAIN, UI_INCOME, UI_WARN };
const WORD pieChartFillColors[3] = {
    BACKGROUND_GREEN | BACKGROUND_BLUE,   /* 青底 */
    BACKGROUND_GREEN,                     /* 绿底 */
    BACKGROUND_RED | BACKGROUND_GREEN     /* 黄底 */
};


/* =====================================================================
 *  一、按月/按分类汇总
 * ===================================================================== */

/* 统计某个月某类型（收入或支出）的合计金额 */
Money sumMonthAmountByType(const char* yearMonthText, int type)
{
    int i;
    Money v = 0;
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        if (b->type != type) continue;
        if (yearMonthText && yearMonthText[0] && strncmp(b->billDate, yearMonthText, 7) != 0) continue;
        v += b->amount;
    }
    return v;
}

/* 统计某个月某个一级分类的合计金额 */
static Money sumMonthAmountByCategory(const char* yearMonthText, int type, const char* cat)
{
    int i;
    Money v = 0;
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        if (b->type != type) continue;
        if (yearMonthText && yearMonthText[0] && strncmp(b->billDate, yearMonthText, 7) != 0) continue;
        if (strcmp(b->primaryCategory, cat) != 0) continue;
        v += b->amount;
    }
    return v;
}

/* 某月按分类汇总，按金额从大到小取前 maxCount 名 */
int summarizeCategoryTotals(const char* yearMonthText, int type, CategorySummary* categorySummaryList, int maxN)
{
    int i, j, n = 0;
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        int found = -1;
        if (b->type != type) continue;
        if (yearMonthText && yearMonthText[0] && strncmp(b->billDate, yearMonthText, 7) != 0) continue;
        for (j = 0; j < n; j++) if (!strcmp(categorySummaryList[j].name, b->primaryCategory)) { found = j; break; }
        if (found < 0) {
            if (n >= maxN) continue;
            memset(&categorySummaryList[n], 0, sizeof(CategorySummary));
            copyStringLimited(categorySummaryList[n].name, b->primaryCategory, 24);
            found = n++;
        }
        categorySummaryList[found].totalAmount += b->amount;
        categorySummaryList[found].billCount++;
    }
    /* 冒泡降序 */
    for (i = 1; i < n; i++) {
        CategorySummary t = categorySummaryList[i];
        j = i - 1;
        while (j >= 0 && categorySummaryList[j].totalAmount < t.totalAmount) { categorySummaryList[j + 1] = categorySummaryList[j]; j--; }
        categorySummaryList[j + 1] = t;
    }
    return n;
}

/* 取某年 12 个月的收入、支出序列，给柱状图用 */
void buildYearMonthlySeries(int year, Money* incomeArray, Money* expenseArray)
{
    int m, i;
    for (m = 0; m < 12; m++) { incomeArray[m] = 0; expenseArray[m] = 0; }
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        int y, mo;
        if (sscanf(b->billDate, "%d-%d", &y, &mo) != 2) continue;
        if (y != year || mo < 1 || mo > 12) continue;
        if (b->type == BILL_TYPE_INCOME) incomeArray[mo - 1] += b->amount;
        else if (b->type == BILL_TYPE_EXPENSE) expenseArray[mo - 1] += b->amount;
    }
}


/* =====================================================================
 *  二、预算读取与写入
 * ===================================================================== */

/* 按月份查预算记录，没有返回空指针 */
static MonthlyBudget* findBudgetByMonth(const char* yearMonthText)
{
    int i, best = -1;
    for (i = 0; i < monthlyBudgetCount; i++) if (!strcmp(allMonthlyBudgets[i].month, yearMonthText)) return &allMonthlyBudgets[i];
    /* 未设置则沿用最近一次的总预算 */
    for (i = 0; i < monthlyBudgetCount; i++)
        if (strcmp(allMonthlyBudgets[i].month, yearMonthText) < 0 && (best < 0 || strcmp(allMonthlyBudgets[i].month, allMonthlyBudgets[best].month) > 0))
            best = i;
    return best >= 0 ? &allMonthlyBudgets[best] : NULL;
}

/* 取某月的总预算额度，没设置返回 0 */
Money getMonthTotalBudget(const char* yearMonthText)
{
    MonthlyBudget* b = findBudgetByMonth(yearMonthText);
    return b ? b->totalBudgetAmount : 0;
}

/* 取某月某个分类的预算额度 */
static Money getMonthCategoryBudget(const char* yearMonthText, const char* cat)
{
    MonthlyBudget* b = findBudgetByMonth(yearMonthText);
    int i;
    if (!b) return 0;
    for (i = 0; i < b->categoryBudgetCount; i++) if (!strcmp(b->primaryCategory[i], cat)) return b->categoryAmounts[i];
    return 0;
}

/* 取某月预算记录，没有就新建一条；
   修复：新建时复制最近月份的总预算和分类预算，保持"未设置时沿用上月" */
static MonthlyBudget* ensureBudgetForMonth(const char* yearMonthText)
{
    int i;
    MonthlyBudget* b;
    MonthlyBudget* prev;
    for (i = 0; i < monthlyBudgetCount; i++) if (!strcmp(allMonthlyBudgets[i].month, yearMonthText)) return &allMonthlyBudgets[i];
    if (monthlyBudgetCount >= MAX_MONTHLY_BUDGET_COUNT) return NULL;
    prev = findBudgetByMonth(yearMonthText);         /* 修复：先记下要沿用的最近月份记录 */
    b = &allMonthlyBudgets[monthlyBudgetCount++];
    memset(b, 0, sizeof(MonthlyBudget));
    copyStringLimited(b->month, yearMonthText, 8);
    if (prev) {                                      /* 修复：连同总预算和分类预算一起复制过来 */
        int j;
        b->totalBudgetAmount = prev->totalBudgetAmount;
        b->categoryBudgetCount = prev->categoryBudgetCount;
        for (j = 0; j < prev->categoryBudgetCount; j++) {
            copyStringLimited(b->primaryCategory[j], prev->primaryCategory[j], 24);
            b->categoryAmounts[j] = prev->categoryAmounts[j];
        }
    }
    return b;
}

/* 设置某月某个分类的预算额度（已有则覆盖） */
static void setMonthCategoryBudget(MonthlyBudget* b, const char* cat, Money amountValue)
{
    int i;
    if (!b) return;
    for (i = 0; i < b->categoryBudgetCount; i++) {
        if (!strcmp(b->primaryCategory[i], cat)) { b->categoryAmounts[i] = amountValue; return; }
    }
    if (b->categoryBudgetCount >= MAX_BUDGET_CATEGORY_COUNT) return;
    copyStringLimited(b->primaryCategory[b->categoryBudgetCount], cat, 24);
    b->categoryAmounts[b->categoryBudgetCount] = amountValue;
    b->categoryBudgetCount++;
}


/* =====================================================================
 *  三、消费健康评分
 * ===================================================================== */

/* 算消费健康评分：储蓄能力 40＋预算执行 35＋结构 15＋稳定性 10 */
static HealthScoreResult calculateHealthScore(const char* yearMonthText)
{
    HealthScoreResult h;
    Money incomeTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_INCOME);
    Money expenseTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_EXPENSE);
    Money budgetTotal = getMonthTotalBudget(yearMonthText);
    CategorySummary categorySummaryList[32];
    int n, i;
    Money previousMonthExpense = 0;

    memset(&h, 0, sizeof(h));
    h.col = UI_WEAK;

    /* 储蓄能力：储蓄率 40% 及以上得满分 */
    if (incomeTotal > 0.005) {
        double rate = (incomeTotal - expenseTotal) / incomeTotal;
        if (rate < 0) rate = 0;
        if (rate > 1) rate = 1;
        h.save = (int)(rate * 2.5 * 40 + 0.5);
        if (h.save > 40) h.save = 40;
    } else {
        h.save = expenseTotal > 0.005 ? 0 : 40;
    }

    /* 预算执行：实际支出 / 预算，100% 以内得满分，超出线性扣分 */
    if (budgetTotal > 0.005) {
        double r = expenseTotal / budgetTotal;
        if (r <= 1.0) h.bud = 35;
        else {
            h.bud = (int)(35 - (r - 1.0) * 70 + 0.5);
            if (h.bud < 0) h.bud = 0;
        }
    } else {
        h.bud = 21;   /* 没设预算，给 60% 基准分 */
    }

    /* 消费结构：非「居住/餐饮」之外的可选消费占比越低越好（过度消费扣分） */
    n = summarizeCategoryTotals(yearMonthText, BILL_TYPE_EXPENSE, categorySummaryList, 32);
    if (expenseTotal > 0.005 && n > 0) {
        Money must = 0;
        for (i = 0; i < n; i++)
            if (!strcmp(categorySummaryList[i].name, "居住") || !strcmp(categorySummaryList[i].name, "餐饮") ||
                !strcmp(categorySummaryList[i].name, "医疗") || !strcmp(categorySummaryList[i].name, "交通"))
                must += categorySummaryList[i].totalAmount;
        {
            double share = must / expenseTotal;         /* 刚需占比 */
            if (share >= 0.7) h.mix = 15;
            else h.mix = (int)(share / 0.7 * 15 + 0.5);
        }
    } else if (expenseTotal <= 0.005) {
        h.mix = 15;
    }

    /* 支出稳定：与上月支出比较，波动越小分越高 */
    {
        char pm[8];
        addMonthsToMonthText(yearMonthText, -1, pm);
        previousMonthExpense = sumMonthAmountByType(pm, BILL_TYPE_EXPENSE);
        if (previousMonthExpense > 0.005 && expenseTotal > 0.005) {
            double d = fabs(expenseTotal - previousMonthExpense) / previousMonthExpense;
            if (d < 0.15) h.stable = 10;
            else if (d > 0.8) h.stable = 0;
            else h.stable = (int)((0.8 - d) / 0.65 * 10 + 0.5);
        } else {
            h.stable = 5;
        }
    }

    h.total = h.save + h.bud + h.mix + h.stable;
    if (h.total >= 85) { h.level = "优秀"; h.col = UI_INCOME; }
    else if (h.total >= 70) { h.level = "良好"; h.col = UI_MAIN; }
    else if (h.total >= 55) { h.level = "一般"; h.col = UI_WARN; }
    else { h.level = "需要改进"; h.col = UI_EXPENSE; }
    return h;
}


/* =====================================================================
 *  四、图表绘制（控制台柱状图；饼图与统计页的图改由 EasyX 绘制）
 * ===================================================================== */

/* =====================================================================
 *  五、页面：概览
 * ===================================================================== */

/* 页面：本月概览（收支卡片、预算进度、健康分、支出构成） */
void showOverviewPage(void)
{
    char yearMonthText[8], textBuffer[64], m1[40], m2[40], m3[40];
    Money incomeTotal, expenseTotal, balanceValue, budgetTotal;
    HealthScoreResult h;
    CategorySummary categorySummaryList[32];
    int n, i;

    getCurrentMonthText(yearMonthText);
    incomeTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_INCOME);
    expenseTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_EXPENSE);
    balanceValue = incomeTotal - expenseTotal;
    budgetTotal = getMonthTotalBudget(yearMonthText);
    h = calculateHealthScore(yearMonthText);

    beginPageFrame("概览");

    moveCursorTo(2, 2);
    setTextColor(UI_WEAK);
    printf("%s · 本月资金状况一目了然", yearMonthText);
    restoreDefaultColor();

    formatMoneyText(expenseTotal, m1);
    formatMoneyText(incomeTotal, m2);
    formatMoneyText(balanceValue, m3);

    /* 三张卡片 */
    moveCursorTo(2, 4);
    setTextColor(UI_WEAK); printf("本月支出");
    moveCursorTo(2, 5);
    setTextColor(UI_EXPENSE); printf("￥ %s", m1);
    moveCursorTo(28, 4);
    setTextColor(UI_WEAK); printf("本月收入");
    moveCursorTo(28, 5);
    setTextColor(UI_INCOME); printf("￥ %s", m2);
    moveCursorTo(54, 4);
    setTextColor(UI_WEAK); printf("本月结余");
    moveCursorTo(54, 5);
    setTextColor(balanceValue >= 0 ? UI_MAIN : UI_EXPENSE);
    printf("￥ %s%s", balanceValue >= 0 ? "+" : "", m3);
    moveCursorTo(80, 4);
    setTextColor(UI_WEAK); printf("总资产");
    moveCursorTo(80, 5);
    setTextColor(UI_STRONG);
    formatMoneyText(computeTotalAssets(), textBuffer);
    printf("￥ %s", textBuffer);
    restoreDefaultColor();

    /* 预算 */
    drawSectionHeader("本月预算执行");
    if (budgetTotal > 0.005) {
        double r = expenseTotal / budgetTotal;
        printf("  ");
        drawProgressBar(50, r, r > 1 ? UI_EXPENSE : (r >= 0.8 ? UI_WARN : UI_INCOME));
        printf("  ");
        if (r > 1) printColoredText("已超支！", UI_EXPENSE);
        else if (r >= 0.8) printColoredText("接近上限，注意节制", UI_WARN);
        else printColoredText("节奏正常", UI_INCOME);
        printf("\n");
    } else {
        setTextColor(UI_WARN);
        printf("  尚未设置本月预算，可到【预算管理】设置\n");
        restoreDefaultColor();
    }

    /* 健康分 */
    drawSectionHeader("消费健康评分");
    {
        char sc[8];
        sprintf(sc, "%d", h.total);
        moveCursorTo(4, getCurrentCursorRow());
        setTextColor(h.col);
        printf("%-4s", sc);
        restoreDefaultColor();
        setTextColor(UI_WEAK);
        printf("/100  ");
        restoreDefaultColor();
        setTextColor(h.col);
        printf("%s\n", h.level);
        restoreDefaultColor();
        printf("  储蓄 %d/40   预算 %d/35   结构 %d/15   稳定 %d/10\n", h.save, h.bud, h.mix, h.stable);
    }

    /* Top 分类 */
    drawSectionHeader("本月支出构成");
    n = summarizeCategoryTotals(yearMonthText, BILL_TYPE_EXPENSE, categorySummaryList, 32);
    if (n == 0) {
        setTextColor(UI_WEAK);
        printf("  本月暂无支出记录\n");
        restoreDefaultColor();
    } else {
        for (i = 0; i < n && i < 6; i++) {
            char amountValue[40];
            formatMoneyText(categorySummaryList[i].totalAmount, amountValue);
            printf("  ");
            printLeftAligned(categorySummaryList[i].name, 8);
            drawProgressBar(28, expenseTotal > 0 ? (double)categorySummaryList[i].totalAmount / expenseTotal : 0, pieChartTextColors[i % 3]);
            printf("  %10s  %4.1f%%\n", amountValue, expenseTotal > 0 ? categorySummaryList[i].totalAmount / expenseTotal * 100 : 0);
            restoreDefaultColor();
        }
    }

    /* 最近流水 */
    drawSectionHeader("最近 6 笔流水");
    rebuildSortedBillIndex();
    if (sortedBillCount == 0) {
        setTextColor(UI_WEAK);
        printf("  还没有任何记录，按 2 开始记第一笔\n");
        restoreDefaultColor();
    } else {
        for (i = 0; i < 6 && i < sortedBillCount; i++) {
            BillRecord* b = &allBillRecords[sortedBillIndexList[i]];
            char amountValue[40];
            formatMoneyText(b->amount, amountValue);
            printf("  %s  ", b->billDate);
            setTextColor(b->type == BILL_TYPE_INCOME ? UI_INCOME : UI_WEAK);
            printf("%s  ", getBillTypeName(b->type));
            restoreDefaultColor();
            printLeftAligned(b->primaryCategory, 8);
            printf("  ");
            printLeftAligned(b->noteText[0] ? b->noteText : "-", 26);
            setTextColor(b->type == BILL_TYPE_INCOME ? UI_INCOME : UI_EXPENSE);
            printRightAligned(b->type == BILL_TYPE_INCOME ? amountValue : prefixMinusSign(amountValue), 12);
            printf("  %s\n", getAccountNameById(b->accountId));
            restoreDefaultColor();
        }
    }

    drawFooterHint("[Enter] 返回主菜单");
    readInputLine(textBuffer, sizeof(textBuffer));
}


/* =====================================================================
 *  一、按月/按分类汇总
 * ===================================================================== */

/* 某年按分类汇总，用于年度 Top5 支出分类 */
int summarizeYearCategoryTotals(int year, int type, CategorySummary* categorySummaryList, int maxN)
{
    int i, j, n = 0;
    for (i = 0; i < billRecordCount; i++) {
        BillRecord* b = &allBillRecords[i];
        int y, found = -1;
        if (b->type != type) continue;
        if (sscanf(b->billDate, "%d", &y) != 1 || y != year) continue;
        for (j = 0; j < n; j++) if (!strcmp(categorySummaryList[j].name, b->primaryCategory)) { found = j; break; }
        if (found < 0) {
            if (n >= maxN) continue;
            memset(&categorySummaryList[n], 0, sizeof(CategorySummary));
            copyStringLimited(categorySummaryList[n].name, b->primaryCategory, 24);
            found = n++;
        }
        categorySummaryList[found].totalAmount += b->amount;
        categorySummaryList[found].billCount++;
    }
    for (i = 1; i < n; i++) {
        CategorySummary t = categorySummaryList[i];
        j = i - 1;
        while (j >= 0 && categorySummaryList[j].totalAmount < t.totalAmount) { categorySummaryList[j + 1] = categorySummaryList[j]; j--; }
        categorySummaryList[j + 1] = t;
    }
    return n;
}


/* =====================================================================
 *  四、图表绘制（控制台字符画）
 * ===================================================================== */

/* 画收入/支出双色柱状图，底部带月份刻度与基线 */
void drawMonthlyBarChart(int x, int baseY, int height, int colW, Money* incomeArray, Money* expenseArray,
                      int n, int firstMonth)
{
    Money mx = 0;
    int i, k;
    for (i = 0; i < n; i++) {
        if (incomeArray[i] > mx) mx = incomeArray[i];
        if (expenseArray[i] > mx) mx = expenseArray[i];
    }
    if (mx <= 0) mx = 1;

    for (i = 0; i < n; i++) {
        int hi = (int)(incomeArray[i] / mx * height + 0.5);
        int ho = (int)(expenseArray[i] / mx * height + 0.5);
        int cx = x + i * colW;
        for (k = 0; k < hi; k++) {
            moveCursorTo(cx, baseY - k);
            setTextColor(BACKGROUND_GREEN);
            printf("  ");
        }
        for (k = 0; k < ho; k++) {
            moveCursorTo(cx + 3, baseY - k);
            setTextColor(BACKGROUND_RED);
            printf("  ");
        }
        restoreDefaultColor();
        moveCursorTo(cx, baseY + 2);
        setTextColor(UI_WEAK);
        printf("%02d", ((firstMonth - 1 + i) % 12) + 1);
        restoreDefaultColor();
    }
    /* 基线与纵轴刻度 */
    setTextColor(UI_WEAK);
    for (i = 0; i <= n * colW; i++) {
        moveCursorTo(x - 1 + i, baseY + 1);
        printf("-");
    }
    {
        char m[40];
        formatMoneyText(mx, m);
        moveCursorTo(x - measureDisplayWidth(m) - 3, baseY - height);
        printf("%s", m);
        moveCursorTo(x - 3, baseY + 1);
        printf("0");
    }
    restoreDefaultColor();
}


/* =====================================================================
 *  九、页面：统计分析
 * ===================================================================== */

/* 页面：统计分析（支出构成饼图＋近 6 个月柱状图） */
void showStatisticsPage(void)
{
    char yearMonthText[8];
    char cmd[64];
    int chartShownOnce = 0;          /* 进页面时自动弹一次图形窗口 */

    getCurrentMonthText(yearMonthText);

    for (;;) {
        CategorySummary categorySummaryList[32];
        int n, i;
        Money incomeTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_INCOME);
        Money expenseTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_EXPENSE);
        char m1[40], m2[40], m3[40];

        beginPageFrame("统计分析");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK); printf("月份："); restoreDefaultColor();
        setTextColor(UI_WARN); printf("%s", yearMonthText); restoreDefaultColor();
        printf("    [m] 换月份");

        formatMoneyText(incomeTotal, m1);
        formatMoneyText(expenseTotal, m2);
        formatMoneyText(incomeTotal - expenseTotal, m3);
        moveCursorTo(48, 2);
        setTextColor(UI_WEAK); printf("收入 ");
        setTextColor(UI_INCOME); printf("%s", m1);
        setTextColor(UI_WEAK); printf("    支出 ");
        setTextColor(UI_EXPENSE); printf("%s", m2);
        setTextColor(UI_WEAK); printf("    结余 ");
        setTextColor(UI_MAIN); printf("%s", m3);
        restoreDefaultColor();

        /* 支出构成：这里只列文字明细，饼图和柱状图交给 EasyX 图形窗口 */
        n = summarizeCategoryTotals(yearMonthText, BILL_TYPE_EXPENSE, categorySummaryList, 32);
        drawSectionHeaderAt(4, "支出构成（明细）");

        if (n == 0) {
            moveCursorTo(4, 7);
            setTextColor(UI_WEAK);
            printf("本月暂无支出记录");
            restoreDefaultColor();
        } else {
            moveCursorTo(4, 6);
            setTextColor(UI_WEAK);
            printf("  ");
            printLeftAligned("分类", 12);
            printRightAligned("金额", 14);
            printRightAligned("占比", 10);
            printRightAligned("笔数", 8);
            restoreDefaultColor();
            moveCursorTo(4, 7);
            setTextColor(UI_WEAK);
            drawHorizontalLine(52, '-');
            restoreDefaultColor();

            for (i = 0; i < n && i < 14; i++) {
                char amountValue[40];
                formatMoneyText(categorySummaryList[i].totalAmount, amountValue);
                moveCursorTo(4, 8 + i);
                setTextColor(pieChartFillColors[i % 3]);
                printf("■ ");
                restoreDefaultColor();
                printLeftAligned(categorySummaryList[i].name, 12);
                printRightAligned(amountValue, 14);
                {
                    char percentText[24];
                    sprintf(percentText, "%.1f%%", expenseTotal > 0 ? categorySummaryList[i].totalAmount / expenseTotal * 100 : 0);
                    printRightAligned(percentText, 10);
                }
                {
                    char countText[16];
                    sprintf(countText, "%d", categorySummaryList[i].billCount);
                    printRightAligned(countText, 8);
                }
            }
        }

        drawSectionHeaderAt(24, "图形视图");
        moveCursorTo(4, 26);
        setTextColor(UI_WEAK);
        printf("饼图（支出构成）与柱状图（近 6 个月收支）由 EasyX 图形窗口绘制");
        restoreDefaultColor();
        moveCursorTo(4, 27);
#ifdef USE_EASYX
        printf("进入本页时自动弹出，按任意键关闭；关掉后按 [v] 可以再看一次");
#else
        setTextColor(UI_WARN);
        printf("当前是无图形版本：请用 build_easyx.bat 编译后再看饼图与柱状图");
        restoreDefaultColor();
#endif
        restoreDefaultColor();

        drawFooterHint("[m]换月份 [v]重看图形 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();

        /* 第一次进页面先把图弹出来（页面已经画好，窗口盖在上面） */
        if (!chartShownOnce) {
            chartShownOnce = 1;
#ifdef USE_EASYX
            showEasyxChartWindow(yearMonthText);
#else
            moveCursorTo(4, 29);
            setTextColor(UI_WARN);
            printf("图形视图需要 EasyX：编译时加 -DUSE_EASYX 并链接 -leasyx");
            restoreDefaultColor();
#endif
        }

        readInputLine(cmd, sizeof(cmd));
        if (cmd[0] == 'm') {
            clearConsoleRow(screenRowCount - 2);       /* 修复：清掉"命令> m"残留，再打印换月提示 */
            moveCursorTo(0, screenRowCount - 2);
            printf("  月份 (如 2026-12): ");
            readInputLine(cmd, sizeof(cmd));
            if (cmd[0]) copyStringLimited(yearMonthText, cmd, 8);
        } else if (cmd[0] == 'v' || cmd[0] == 'V') {
#ifdef USE_EASYX
            showEasyxChartWindow(yearMonthText);          /* 打开 EasyX 窗口看图，按键关闭 */
#else
            moveCursorTo(4, 29);
            setTextColor(UI_WARN);
            printf("图形视图需要 EasyX：编译时加 -DUSE_EASYX 并链接 -leasyx");
            restoreDefaultColor();
#endif
        } else if (cmd[0] == 'q' || cmd[0] == 0) {
            return;
        }
    }
}


/* =====================================================================
 *  十、页面：预算管理
 * ===================================================================== */

/* 页面：预算管理（总预算、分类预算、80% 预警与超支告警） */
void showBudgetManagePage(void)
{
    char yearMonthText[8];
    char cmd[64];

    getCurrentMonthText(yearMonthText);

    for (;;) {
        Money budgetTotal, expenseTotal;
        int i, cn = getPrimaryCategoryCount(BILL_TYPE_EXPENSE);
        char m1[40];

        budgetTotal = getMonthTotalBudget(yearMonthText);
        expenseTotal = sumMonthAmountByType(yearMonthText, BILL_TYPE_EXPENSE);
        formatMoneyText(budgetTotal, m1);

        beginPageFrame("预算管理");
        moveCursorTo(2, 2);
        setTextColor(UI_WEAK); printf("月份："); restoreDefaultColor();
        setTextColor(UI_WARN); printf("%s", yearMonthText); restoreDefaultColor();
        printf("    [m] 换月份    [t] 设置总预算    [c] 设置分类预算");

        drawSectionHeaderAt(4, "总预算");
        if (budgetTotal > 0.005) {
            double r = expenseTotal / budgetTotal;
            char used[40], rest[40];
            formatMoneyText(expenseTotal, used);
            formatMoneyText(budgetTotal - expenseTotal, rest);
            moveCursorTo(4, 5);
            setTextColor(UI_WEAK); printf("预算 ");
            restoreDefaultColor(); printf("￥%s", m1);
            setTextColor(UI_WEAK); printf("    已支出 ");
            restoreDefaultColor(); setTextColor(UI_EXPENSE); printf("￥%s", used);
            setTextColor(UI_WEAK); printf("    剩余 ");
            restoreDefaultColor(); setTextColor(UI_INCOME); printf("￥%s", rest);
            restoreDefaultColor();

            moveCursorTo(4, 6);
            printf("  ");
            drawProgressBar(56, r, r > 1 ? UI_EXPENSE : (r >= 0.8 ? UI_WARN : UI_INCOME));
            printf("  %5.1f%%   ", r * 100);
            if (r > 1) printColoredText("超支告警", UI_EXPENSE);
            else if (r >= 0.8) printColoredText("已达 80%，注意控制", UI_WARN);
            else printColoredText("执行良好", UI_INCOME);
            printf("\n");
        } else {
            moveCursorTo(4, 5);
            setTextColor(UI_WARN);
            printf("本月尚未设置总预算，按 t 设置");
            restoreDefaultColor();
        }

        drawSectionHeaderAt(9, "分类预算");
        moveCursorTo(2, 10);
        setTextColor(UI_WEAK);
        printf("%-10s%12s%12s%12s%9s   %s", "分类", "预算", "已支出", "剩余", "执行率", "状态");
        restoreDefaultColor();
        moveCursorTo(2, 11);
        setTextColor(UI_WEAK);
        drawHorizontalLine(96, '-');
        restoreDefaultColor();

        for (i = 0; i < cn; i++) {
            const char* name = getPrimaryCategoryName(BILL_TYPE_EXPENSE, i);
            Money cb = getMonthCategoryBudget(yearMonthText, name);
            Money used = sumMonthAmountByCategory(yearMonthText, BILL_TYPE_EXPENSE, name);
            moveCursorTo(2, 12 + i);
            setTextColor(UI_STRONG);
            printf("%-10s", name);
            restoreDefaultColor();
            if (cb > 0.005) {
                double r = used / cb;
                char b1[40], b2[40], b3[40];
                formatMoneyText(cb, b1);
                formatMoneyText(used, b2);
                formatMoneyText(cb - used, b3);
                printRightAligned(b1, 12);
                printRightAligned(b2, 12);
                setTextColor(cb - used >= 0 ? UI_INCOME : UI_EXPENSE);
                printRightAligned(b3, 12);
                printf("%8.0f%%   ", r * 100);
                if (r > 1) printColoredText("超支", UI_EXPENSE);
                else if (r >= 0.8) printColoredText("预警", UI_WARN);
                else printColoredText("正常", UI_INCOME);
                printf("\n");
            } else {
                char b2[40];
                formatMoneyText(used, b2);
                setTextColor(UI_WEAK);
                printf("%12s", "-");
                printRightAligned(b2, 12);
                printf("%12s%9s   %s", "-", "-", "未设置");
                restoreDefaultColor();
            }
        }

        moveCursorTo(2, 23);
        setTextColor(UI_WEAK);
        printf("说明：预算按月独立保存，某月未设置时沿用最近一次的总预算。");
        restoreDefaultColor();

        drawFooterHint("[t]总预算 [c]分类预算 [m]换月 [q]返回");
        moveCursorTo(0, screenRowCount - 2);
        setTextColor(UI_MAIN); printf("命令> "); restoreDefaultColor();
        readInputLine(cmd, sizeof(cmd));

        if (cmd[0] == 't') {
            MonthlyBudget* b;
            Money v = askMoneyValue("本月总预算（0 = 取消预算）", budgetTotal);
            b = ensureBudgetForMonth(yearMonthText);
            if (b) { b->totalBudgetAmount = v; saveAllDataToFile(); autoBackupIfDataChanged(); }
        } else if (cmd[0] == 'c') {
            int sel;
            char line[256];
            clearConsoleRow(screenRowCount - 2);       /* 修复：清掉"命令> c"残留，再打印分类列表 */
            moveCursorTo(0, screenRowCount - 2);
            printf("  分类: ");
            for (i = 0; i < cn; i++) printf("[%d]%s ", i + 1, getPrimaryCategoryName(BILL_TYPE_EXPENSE, i));
            clearConsoleRow(screenRowCount - 1);       /* 修复：第二行提示前也先清干净 */
            printf("\n  请输入编号: ");
            readInputLine(line, sizeof(line));
            sel = atoi(line);
            if (sel >= 1 && sel <= cn) {
                /* 修复：先取默认值（沿用上月的分类预算），再 ensure，默认值不再被空记录冲成 0 */
                const char* catName = getPrimaryCategoryName(BILL_TYPE_EXPENSE, sel - 1);
                Money def = getMonthCategoryBudget(yearMonthText, catName);
                MonthlyBudget* b = ensureBudgetForMonth(yearMonthText);
                Money v = askMoneyValue("该分类预算（0 = 取消）", def);
                setMonthCategoryBudget(b, catName, v);
                saveAllDataToFile();
                autoBackupIfDataChanged();
            }
        } else if (cmd[0] == 'm') {
            clearConsoleRow(screenRowCount - 2);       /* 修复：清掉"命令> m"残留，再打印换月提示 */
            moveCursorTo(0, screenRowCount - 2);
            printf("  月份 (如 2026-12): ");
            readInputLine(cmd, sizeof(cmd));
            if (cmd[0]) copyStringLimited(yearMonthText, cmd, 8);
        } else if (cmd[0] == 'q') {
            return;
        }
    }
}

#ifdef USE_EASYX
/* =====================================================================
 *  五、EasyX 图形视图（可选，默认不启用）
 *  ---------------------------------------------------------------------
 *  控制台里的饼图和柱状图是用"背景色空格"拼出来的，够用但不够直观。
 *  题目要求用 EasyX 绘制统计报表，所以这里再提供一个真正的图形窗口：
 *  在统计分析页按 v 打开，看图时按任意键关闭，控制台界面原样保留。
 *
 *  只有编译时加了 -DUSE_EASYX 并链接 EasyX 才有这个功能；
 *  默认编译不需要 EasyX，命令行版照样能跑。
 * ===================================================================== */

/* 设置 EasyX 字体：字号 + 是否加粗，字体统一用微软雅黑 */
static void easyxSetFont(int fontSize, int isBold)
{
    LOGFONT fontStyle;
    gettextstyle(&fontStyle);
    fontStyle.lfHeight = fontSize;
    fontStyle.lfWidth  = 0;
    fontStyle.lfWeight = isBold ? FW_BOLD : FW_NORMAL;
    fontStyle.lfQuality = ANTIALIASED_QUALITY;   /* 透明背景下抗锯齿更干净 */
    copyStringLimited(fontStyle.lfFaceName, "微软雅黑", LF_FACESIZE);
    settextstyle(&fontStyle);
}

/* 在图形窗口的指定位置写一行带颜色的字 */
static void easyxText(int x, int y, const char* content, COLORREF textColor,
                      int fontSize, int isBold)
{
    easyxSetFont(fontSize, isBold);
    settextcolor(textColor);
    outtextxy(x, y, content);
}

/* 打开图形窗口：左边环形饼图（本月支出构成），右边柱状图（近 6 个月收支） */
void showEasyxChartWindow(const char* yearMonthText)
{
    /* 配色跟命令行界面保持一致：青、绿、黄，加一个红色专门给支出柱 */
    static const COLORREF chartColors[3] = {
        RGB( 74, 186, 196), RGB( 96, 190, 124), RGB(226, 190, 96)
    };
    static const COLORREF expenseBarColor = RGB(196, 96, 96);

    const COLORREF backgroundColor = RGB(26, 28, 32);   /* 深色底 */
    const COLORREF cardColor       = RGB(34, 37, 42);   /* 环形图挖空色 */
    const COLORREF normalTextColor = RGB(235, 238, 242);
    const COLORREF weakTextColor   = RGB(150, 155, 162);

    CategorySummary categoryList[16];
    int    categoryCount = summarizeCategoryTotals(yearMonthText, BILL_TYPE_EXPENSE,
                                                   categoryList, 16);
    Money  monthIncome   = sumMonthAmountByType(yearMonthText, BILL_TYPE_INCOME);
    Money  monthExpense  = sumMonthAmountByType(yearMonthText, BILL_TYPE_EXPENSE);
    Money  incomeSeries[6], expenseSeries[6];
    double categoryTotal = 0;
    char   textBuffer[128];
    int    index;

    /* 先算好近 6 个月的收支，再开窗口，避免窗口卡顿 */
    for (index = 0; index < 6; index++) {
        char monthText[8];
        addMonthsToMonthText(yearMonthText, index - 5, monthText);
        incomeSeries[index]  = sumMonthAmountByType(monthText, BILL_TYPE_INCOME);
        expenseSeries[index] = sumMonthAmountByType(monthText, BILL_TYPE_EXPENSE);
    }

    initgraph(980, 640);
    setbkcolor(backgroundColor);
    cleardevice();

    /* ---- 顶部标题 ---- */
    easyxText(32, 20, "支出构成与近 6 个月收支", normalTextColor, 26, 1);
    sprintf(textBuffer, "%s    收入 ￥%.2f    支出 ￥%.2f",
            yearMonthText, monthIncome, monthExpense);
    easyxText(34, 60, textBuffer, weakTextColor, 16, 0);

    /* ---- 左侧：环形饼图 ---- */
    {
        int    centerX = 246, centerY = 340;
        int    outerRadius = 130, innerRadius = 58;
        double startAngle = 0;

        for (index = 0; index < categoryCount; index++)
            categoryTotal += categoryList[index].totalAmount;

        if (categoryTotal <= 0) {
            easyxText(centerX - 56, centerY - 12, "本月暂无支出", weakTextColor, 18, 0);
        } else {
            /* 按金额从大到小逐块画扇形，角度必须递增 */
            for (index = 0; index < categoryCount && index < 8; index++) {
                double sweepAngle = categoryList[index].totalAmount / categoryTotal * 6.2831853;
                setfillcolor(chartColors[index % 3]);
                setlinecolor(chartColors[index % 3]);
                solidpie(centerX - outerRadius, centerY - outerRadius,
                         centerX + outerRadius, centerY + outerRadius,
                         startAngle, startAngle + sweepAngle);
                startAngle += sweepAngle;
            }

            /* 中间挖个圆，做成环形（比实心饼图好看） */
            setfillcolor(cardColor);
            setlinecolor(cardColor);
            solidcircle(centerX, centerY, innerRadius);

            /* 圆心写合计金额 */
            easyxText(centerX - textwidth("合计") / 2, centerY - 34,
                      "合计", weakTextColor, 13, 0);
            sprintf(textBuffer, "%.0f", categoryTotal);
            easyxSetFont(22, 1);
            settextcolor(normalTextColor);
            outtextxy(centerX - textwidth(textBuffer) / 2, centerY - 12, textBuffer);
        }

        /* 图例：两列排开，颜色与扇区一一对应 */
        for (index = 0; index < categoryCount && index < 8; index++) {
            int legendX = 40 + (index % 2) * 205;
            int legendY = 490 + (index / 2) * 26;

            setfillcolor(chartColors[index % 3]);
            setlinecolor(chartColors[index % 3]);
            solidrectangle(legendX, legendY + 4, legendX + 14, legendY + 18);

            sprintf(textBuffer, "%s  %.1f%%", categoryList[index].name,
                    categoryList[index].totalAmount / categoryTotal * 100);
            easyxText(legendX + 22, legendY, textBuffer, weakTextColor, 15, 0);
        }
    }

    /* ---- 右侧：近 6 个月收支柱状图 ---- */
    {
        int   baseX = 596, baseY = 470;
        int   slotWidth = 62, barWidth = 20, maxBarHeight = 250;
        Money maxValue = 1;

        easyxText(baseX - 20, 176, "近 6 个月收支", normalTextColor, 18, 1);
        easyxText(baseX - 20, 204, "绿 = 收入    红 = 支出", weakTextColor, 14, 0);

        for (index = 0; index < 6; index++) {
            if (incomeSeries[index]  > maxValue) maxValue = incomeSeries[index];
            if (expenseSeries[index] > maxValue) maxValue = expenseSeries[index];
        }

        /* 基线 */
        setlinecolor(RGB(70, 74, 80));
        line(baseX - 26, baseY, baseX + slotWidth * 6 - 20, baseY);

        for (index = 0; index < 6; index++) {
            int incomeHeight  = (int)(incomeSeries[index]  / maxValue * maxBarHeight);
            int expenseHeight = (int)(expenseSeries[index] / maxValue * maxBarHeight);
            int leftX = baseX + index * slotWidth;
            char monthText[8];

            setfillcolor(chartColors[1]);
            setlinecolor(chartColors[1]);
            solidrectangle(leftX, baseY - incomeHeight, leftX + barWidth, baseY - 1);

            setfillcolor(expenseBarColor);
            setlinecolor(expenseBarColor);
            solidrectangle(leftX + barWidth + 6, baseY - expenseHeight,
                           leftX + barWidth * 2 + 6, baseY - 1);

            /* 底部月份刻度 */
            addMonthsToMonthText(yearMonthText, index - 5, monthText);
            sprintf(textBuffer, "%s", monthText + 5);
            easyxText(leftX + 6, baseY + 10, textBuffer, weakTextColor, 15, 0);
        }

        /* 纵轴最高值 */
        sprintf(textBuffer, "%.0f", (double)maxValue);
        easyxText(baseX - 30 - textwidth(textBuffer),
                  baseY - maxBarHeight - 10, textBuffer, weakTextColor, 14, 0);
    }

    easyxText(32, 598, "按任意键关闭图形窗口，回到命令行界面", weakTextColor, 15, 0);

    _getch();          /* EasyX 图形窗口专用的按键等待 */
    closegraph();      /* 关掉图形窗口，控制台界面由页面自己重画 */
}
#endif /* USE_EASYX */
