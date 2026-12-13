#include <stdio.h>
#include <string.h>
#include "controller.h"

void log_append(event_log_t *l, event_kind_t kind, const char *text, int delta)
{
    if (l->len == LOG_CAP) {
        /* 满了就整体前移一格，保留最近的记录 */
        memmove(&l->buf[0], &l->buf[1], sizeof(event_t) * (LOG_CAP - 1));
        l->len = LOG_CAP - 1;
    }
    event_t *e = &l->buf[l->len++];
    e->kind = kind;
    e->score_delta = delta;
    snprintf(e->text, sizeof e->text, "%s", text);
}

void log_clear(event_log_t *l)
{
    l->len = 0;
}

int log_export(const event_log_t *l, const char *path)
{
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    fprintf(fp, "seq\tkind\tdelta\ttext\n");
    for (int i = 0; i < l->len; ++i)
        fprintf(fp, "%d\t%d\t%d\t%s\n", i + 1, (int)l->buf[i].kind,
                l->buf[i].score_delta, l->buf[i].text);
    fclose(fp);
    return l->len;
}
