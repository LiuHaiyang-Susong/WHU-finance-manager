/* =====================================================================
 *  core.h  ——  core 模块：账户与记账核心
 *  ---------------------------------------------------------------------
 *  负责人：成员 A
 *  职责  ：账户体系、收支账单增删、转账、快速记账模板、周期账单自动入账、
 *          账单筛选，以及"记一笔 / 流水明细 / 账户转账 / 模板 / 周期账单"五个页面。
 *  说明  ：这里只放"函数声明 + 用法注释"，实现都在同名 .cpp 里；
 *          所有模块共用 common.h 里的数据类型、全局变量和工具函数。
 * ===================================================================== */

#ifndef PERSONAL_FINANCE_CORE_H
#define PERSONAL_FINANCE_CORE_H

#include "common.h"

/* =====================================================================
 *  对外接口（别的模块可以调用这些函数）
 * ===================================================================== */

/* 取一级分类的个数（支出、收入各一套分类表） */
int getPrimaryCategoryCount(int type);

/* 取第 index 个一级分类的名字 */
const char* getPrimaryCategoryName(int type, int i);

/* 账单类型转中文：支出 / 收入 / 转账 */
const char* getBillTypeName(int t);

/* 把"支出/收入/转账"解析成类型编号，认不出返回 -1 */
int parseBillTypeName(const char* s);

/* 按账户编号取账户名，找不到返回"未知账户" */
const char* getAccountNameById(int id);

/* 按账户名查编号，CSV 导入时用来对上账户 */
int findAccountIdByName(const char* name);

/* 新建账户，编号自增，返回新账户的编号 */
int addAccount(const char* name, int type, Money init);

/* 算账户可用余额＝初始余额＋转入－转出－手续费＋收入－支出－已存进储蓄目标的钱 */
Money computeAccountBalance(int id);

/* 所有账户可用余额相加，再加上锁在储蓄目标里的钱，得到总资产 */
Money computeTotalAssets(void);

/* 某个账户里已经存进储蓄目标、被锁住的钱 */
Money computeLockedAmountByAccount(int accountId);

/* 所有储蓄目标里锁住的钱合计 */
Money computeTotalLockedAmount(void);

/* 弹出账户列表让用户挑一个，返回账户编号；defaultIndex 是默认选中的序号 */
int chooseAccountByList(const char* label, int defaultIndex);

/* 往第 goalIndex 个储蓄目标存一笔钱：从 accountId 账户扣款，余额随之减少。
   余额不足、目标不存在、金额不为正、存入笔数已满都会失败，成功返回 1 */
int depositIntoSavingGoal(int goalIndex, int accountId, Money amount, const char* dateText);

/* 销毁第 goalIndex 个储蓄目标：里面锁着的钱按来源退回各账户 */
void removeSavingGoalAt(int goalIndex);

/* 这笔账单扣款后余额够不够：支出看"余额 ≥ 金额"，转账看"转出账户余额 ≥ 金额＋手续费"。
   收入不扣款，恒返回 1；余额不够返回 0，调用方应当拒绝记账 */
int canAffordBillRecord(int type, Money amount, int accountId, Money transferFee);

/* 新增一条账单，编号自增，并同步更新排序索引 */
int addBillRecord(int type, Money amount, const char* primaryCategoryName, const char* secondaryCategoryName,
                   int accountId, int targetAccountId, Money transferFee, const char* dateText,
                   const char* noteText, const char* tagText, int recurringRuleId);

/* 按日期重建"账单排序下标表"，列表页照着这个顺序显示 */
void rebuildSortedBillIndex(void);

/* 检查周期账单：本月到期的自动补记一笔 */
void generateDueRecurringBills(void);

/* 记账表单：一步一步问完类型、分类、账户、金额、日期、备注 */
int editBillForm(BillEditForm* f, const char* title);

/* 页面：记一笔（手工录入或从常用模板一键入账） */
void showRecordEntryPage(void);

/* 页面：流水明细（筛选、翻页、编辑、删除） */
void showBillListPage(void);

/* 页面：账户与转账（新建、改名、改初始余额、转账） */
void showAccountManagePage(void);

/* 页面：记账模板（常用条目一键入账） */
void showTemplateManagePage(void);

/* 页面：周期账单（房租、订阅按月自动入账） */
void showRecurringBillPage(void);

#endif /* PERSONAL_FINANCE_CORE_H */
