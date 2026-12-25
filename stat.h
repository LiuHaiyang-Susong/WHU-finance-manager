/* =====================================================================
 *  stat.h  ——  stat 模块：统计报表与图表绘制
 *  ---------------------------------------------------------------------
 *  负责人：成员 B
 *  职责  ：按月/按分类汇总、年度汇总、预算读取、消费健康评分，
 *          控制台环形图与柱状图、EasyX 图形视图，以及"概览 / 统计 / 预算"三个页面。
 *  说明  ：这里只放"函数声明 + 用法注释"，实现都在同名 .cpp 里；
 *          所有模块共用 common.h 里的数据类型、全局变量和工具函数。
 * ===================================================================== */

#ifndef PERSONAL_FINANCE_STAT_H
#define PERSONAL_FINANCE_STAT_H

#include "common.h"

/* =====================================================================
 *  对外接口（别的模块可以调用这些函数）
 * ===================================================================== */

/* 统计某个月某类型（收入或支出）的合计金额 */
Money sumMonthAmountByType(const char* yearMonthText, int type);

/* 某月按分类汇总，按金额从大到小取前 maxCount 名 */
int summarizeCategoryTotals(const char* yearMonthText, int type, CategorySummary* categorySummaryList, int maxN);

/* 取某年 12 个月的收入、支出序列，给柱状图用 */
void buildYearMonthlySeries(int year, Money* incomeArray, Money* expenseArray);

/* 取某月的总预算额度，没设置返回 0 */
Money getMonthTotalBudget(const char* yearMonthText);

/* 页面：本月概览（收支卡片、预算进度、健康分、支出构成） */
void showOverviewPage(void);

/* 某年按分类汇总，用于年度 Top5 支出分类 */
int summarizeYearCategoryTotals(int year, int type, CategorySummary* categorySummaryList, int maxN);

/* 画收入/支出双色柱状图，底部带月份刻度与基线 */
void drawMonthlyBarChart(int x, int baseY, int height, int colW, Money* incomeArray, Money* expenseArray,
                      int n, int firstMonth);

/* 页面：统计分析（文字明细；饼图与近 6 个月柱状图由 EasyX 图形窗口绘制） */
void showStatisticsPage(void);

/* 页面：预算管理（总预算、分类预算、80% 预警与超支告警） */
void showBudgetManagePage(void);

#ifdef USE_EASYX
/* 用 EasyX 打开一个图形窗口：本月支出构成环形图 + 近 6 个月收支柱状图。
   需要在编译时定义 USE_EASYX 并链接 EasyX（-leasyx），详见 common.h 顶部说明。 */
void showEasyxChartWindow(const char* yearMonthText);
#endif

/* 图表配色表：3 种颜色循环，别的模块画图时也复用这一套 */
extern const WORD pieChartTextColors[3];
extern const WORD pieChartFillColors[3];

#endif /* PERSONAL_FINANCE_STAT_H */
