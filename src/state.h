#ifndef STATE_H
#define STATE_H

/* 回合状态：一次交换必须按顺序走完，不能跳步。
   WAIT  等待输入（唯一接受点击的状态）
   SWAP  已交换两格
   VALIDATE 验证合法性（是否相邻、是否形成消除）
   SCAN  扫描匹配
   CLEAR 消除
   FALL  下落与补充
   RESCAN 再次扫描（级联）
   SETTLE 结算（计分、关卡判定）
   OVER  本局结束（胜或负） */
typedef enum {
    ST_WAIT = 0,
    ST_SWAP,
    ST_VALIDATE,
    ST_SCAN,
    ST_CLEAR,
    ST_FALL,
    ST_RESCAN,
    ST_SETTLE,
    ST_OVER,
    ST_COUNT
} state_t;

const char *state_name(state_t s);

/* 是否允许从 from 迁移到 to。非法迁移由 controller 断言拦住。 */
int state_can_go(state_t from, state_t to);

#endif
