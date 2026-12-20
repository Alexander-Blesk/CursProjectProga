#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_POINTS 100
#define MAX_EVENTS 100
#define SUBSYS_NUM 3
#define DEFAULT_LAG 3
#define DEFAULT_LOW -1.5f
#define DEFAULT_HIGH 20.0f
#define EPS_LIMIT 1e-6f

#define RES_OK 0
#define RES_EARLY 1
#define RES_EMPTY 2
#define RES_DIV0 3
#define RES_NEG_LOG 4
#define RES_INVALID 5

#define FLAG_NORMAL 0
#define FLAG_ALARM 1
#define FLAG_ERROR 2
#define FLAG_GAP 3

#define MODE_NONE 0
#define MODE_DEMO 1
#define MODE_INPUT 2
#define MODE_FILE 3

#define LOAD_OK 0
#define LOAD_ERR_OPEN 1
#define LOAD_ERR_EMPTY 2
#define LOAD_ERR_FMT 3
#define LOAD_ERR_NAME 4
#define LOAD_ERR_LIMIT 5

typedef struct {
    int step;
    int exists;
    float raw;
    float metric;
    int err_code;
    int flag;
} Point;

typedef struct {
    const char* name;
    Point data[MAX_POINTS];
    int count;
} SubsysData;

typedef struct {
    int moment;
    int kind;
    float val;
} EventRecord;

int load_demo_v6(SubsysData list[SUBSYS_NUM]);
int load_text_file(const char* path, SubsysData list[SUBSYS_NUM], int* max_steps);
int input_user_rows(SubsysData list[SUBSYS_NUM], int* max_steps);
int compute_ln_diff(float cur, float base, float* result);
int get_point_flag(int err_code, float metric, float low, float high);
int calc_subsys_metrics(SubsysData* s, int lag, float low, float high);
int check_one_alarm(int f0, int f1, int f2);
int collect_events(const SubsysData list[SUBSYS_NUM], int max_steps, EventRecord events[]);
void build_full_report(SubsysData list[SUBSYS_NUM], int max_steps, int lag,
    float low, float high, EventRecord events[], int* ev_count);
void show_event_log(const EventRecord events[], int ev_count);
void show_input_data(const SubsysData list[SUBSYS_NUM], int max_steps);

int main(void) {
    SubsysData sys[SUBSYS_NUM] = { { "RPC" },{ "NIC" },{ "HDD" } };
    EventRecord events[MAX_EVENTS];
    char path[256];
    int mode = MODE_NONE;
    int done = 0;
    int total_steps = 0;
    int lag = DEFAULT_LAG;
    float low = DEFAULT_LOW;
    float high = DEFAULT_HIGH;
    int ev_count = 0;
    int choice = -1;
    int rc, next_lag, next_steps, status, ch;
    float next_low, next_high;

    setlocale(LC_CTYPE, "RUS");

    puts("Анализ телеметрии облачной инфраструктуры (вариант 6)");
    puts("Подсистемы: RPC, NIC, HDD | Показатель: Q[i] = ln(X[i] / X[i - k])\n");

    do {
        printf("Состояние: %s | Отсчетов: %d | Шаг k = %d | Границы: [%.2f; %.2f]\n",
            mode == MODE_NONE ? "не загружено" :
            (mode == MODE_DEMO ? "вариант 6" :
                (mode == MODE_FILE ? "файл" : "ручной ввод")),
            total_steps, lag, low, high);
        puts("1 - Загрузить набор варианта 6 (5 отсчетов)");
        puts("2 - Ручной ввод данных (RPC NIC HDD или '-' при пропуске)");
        puts("3 - Изменить шаг k");
        puts("4 - Изменить границы нормы [Lmin; Lmax]");
        puts("5 - Выполнить анализ и вывести отчёт");
        puts("6 - Вывести журнал событий");
        puts("7 - Вывести исходные данные");
        puts("8 - Загрузить из файла TEST.txt (формат: K,T,X)");
        puts("0 - Выход");
        printf("> Команда: ");

        rc = scanf("%d", &choice);
        if (rc == EOF) {
            break;
        }
        if (rc != 1) {
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            choice = -1;
        }

        switch (choice) {
        case 1:
            total_steps = load_demo_v6(sys);
            mode = MODE_DEMO;
            done = 0;
            puts("\n[OK] Загружены данные варианта 6:");
            show_input_data(sys, total_steps);
            break;

        case 2:
            printf("\nВведите число отсчетов (1..%d) и тройки (RPC NIC HDD или '-'): ", MAX_POINTS);
            status = input_user_rows(sys, &next_steps);
            if (status == 1) {
                total_steps = next_steps;
                mode = MODE_INPUT;
                done = 0;
                printf("[OK] Загружено отсчетов: %d.\n", total_steps);
                show_input_data(sys, total_steps);
            }
            else if (status == 0) {
                printf("[!] Ошибка ввода (нужно 1..%d отсчетов и по 3 значения или '-').\n\n", MAX_POINTS);
            }
            else {
                puts("\n[!] Ввод прерван (EOF).\n");
            }
            break;

        case 3:
            printf("\nНовый шаг k (1..%d): ", MAX_POINTS - 1);
            if (scanf("%d", &next_lag) != 1) {
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                puts("[!] Неверный ввод.\n");
            }
            else if (next_lag < 1 || next_lag >= MAX_POINTS) {
                printf("[!] k должно быть в диапазоне 1..%d.\n\n", MAX_POINTS - 1);
            }
            else {
                lag = next_lag;
                done = 0;
                printf("[OK] Задан шаг k = %d.\n\n", lag);
            }
            break;

        case 4:
            printf("\nНовые границы Lmin и Lmax: ");
            if (scanf("%f %f", &next_low, &next_high) != 2 || next_low >= next_high) {
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                puts("[!] Ошибка: требуется Lmin < Lmax.\n");
            }
            else {
                low = next_low;
                high = next_high;
                done = 0;
                printf("[OK] Границы обновлены: [%.2f; %.2f].\n\n", low, high);
            }
            break;

        case 5:
            if (mode == MODE_NONE) {
                puts("\n[!] Сначала загрузите данные (пункт 1, 2 или 8).\n");
            }
            else {
                build_full_report(sys, total_steps, lag, low, high, events, &ev_count);
                done = 1;
            }
            break;

        case 6:
            if (mode == MODE_NONE) {
                puts("\n[!] Данные ещё не загружены.\n");
            }
            else if (!done) {
                puts("\n[!] Сначала выполните анализ (пункт 5).\n");
            }
            else {
                show_event_log(events, ev_count);
                puts("");
            }
            break;

        case 7:
            if (mode == MODE_NONE) {
                puts("\n[!] Исходные данные отсутствуют.\n");
            }
            else {
                puts("");
                show_input_data(sys, total_steps);
            }
            break;

        case 8:
            printf("\nВведите имя файла (например, TEST.txt): ");
            if (scanf("%255s", path) != 1) {
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                puts("[!] Ошибка чтения имени файла.\n");
                break;
            }
            status = load_text_file(path, sys, &next_steps);
            if (status == LOAD_OK) {
                total_steps = next_steps;
                mode = MODE_FILE;
                done = 0;
                printf("[OK] Файл '%s' загружен (отсчетов до %d):\n", path, total_steps);
                show_input_data(sys, total_steps);
            }
            else if (status == LOAD_ERR_OPEN) {
                printf("[!] Не удалось открыть файл '%s'.\n\n", path);
            }
            else if (status == LOAD_ERR_EMPTY) {
                puts("[!] Файл пуст — записей не найдено.\n");
            }
            else if (status == LOAD_ERR_NAME) {
                puts("[!] Неизвестная подсистема (ожидаются RPC, NIC, HDD).\n");
            }
            else if (status == LOAD_ERR_LIMIT) {
                printf("[!] Превышен лимит отсчетов (%d).\n\n", MAX_POINTS);
            }
            else {
                puts("[!] Ошибка формата (ожидается K,T,X через запятую).\n");
            }
            break;

        case 0:
            puts("\nЗавершение работы.");
            break;

        default:
            puts("\n[!] Неизвестная команда (введите 0..8).\n");
            break;
        }
    } while (choice != 0);

    return 0;
}

int load_demo_v6(SubsysData list[SUBSYS_NUM]) {
    const int p_rpc[5] = { 1, 1, 1, 1, 1 };
    const float v_rpc[5] = { 45.5f, 46.0f, 46.5f, 47.0f, 52.9f };
    const int p_nic[5] = { 1, 1, 1, 0, 1 };
    const float v_nic[5] = { 55.6f, 53.6f, 57.0f, 0.0f, 53.0f };
    const int p_hdd[5] = { 1, 0, 1, 1, 1 };
    const float v_hdd[5] = { 33.9f, 0.0f, 32.4f, 31.6f, 30.9f };
    int i, j;

    for (i = 0; i < SUBSYS_NUM; i++) {
        list[i].count = 5;
        for (j = 0; j < 5; j++) {
            list[i].data[j].step = j + 1;
            list[i].data[j].metric = 0.0f;
            list[i].data[j].err_code = RES_EARLY;
            list[i].data[j].flag = FLAG_NORMAL;
        }
    }

    for (i = 0; i < 5; i++) {
        list[0].data[i].exists = p_rpc[i];
        list[0].data[i].raw = v_rpc[i];
        list[1].data[i].exists = p_nic[i];
        list[1].data[i].raw = v_nic[i];
        list[2].data[i].exists = p_hdd[i];
        list[2].data[i].raw = v_hdd[i];
    }
    return 5;
}

int load_text_file(const char* path, SubsysData list[SUBSYS_NUM], int* max_steps) {
    FILE* fp;
    SubsysData buf[SUBSYS_NUM] = { { "RPC" },{ "NIC" },{ "HDD" } };
    char tag[16];
    int ch, i, j, step, idx;
    int total = 0;
    int need_next = 0;
    int max_s = 0;
    float val;

    for (idx = 0; idx < SUBSYS_NUM; idx++) {
        buf[idx].count = 0;
        for (j = 0; j < MAX_POINTS; j++) {
            buf[idx].data[j].step = j + 1;
            buf[idx].data[j].exists = 0;
            buf[idx].data[j].raw = 0.0f;
            buf[idx].data[j].metric = 0.0f;
            buf[idx].data[j].err_code = RES_EARLY;
            buf[idx].data[j].flag = FLAG_NORMAL;
        }
    }

    fp = fopen(path, "r");
    if (fp == NULL) {
        return LOAD_ERR_OPEN;
    }

    for (;;) {
        while ((ch = fgetc(fp)) != EOF && isspace((unsigned char)ch)) {}
        if (ch == EOF) {
            break;
        }
        ungetc(ch, fp);

        i = 0;
        while ((ch = fgetc(fp)) != EOF && ch != ',' && !isspace((unsigned char)ch)) {
            if (i < 15) {
                tag[i++] = (char)ch;
            }
        }
        tag[i] = '\0';
        if (i == 0) {
            fclose(fp);
            return LOAD_ERR_FMT;
        }
        while (ch != EOF && isspace((unsigned char)ch)) {
            ch = fgetc(fp);
        }
        if (ch != ',') {
            fclose(fp);
            return LOAD_ERR_FMT;
        }

        if (strcmp(tag, "RPC") == 0) {
            idx = 0;
        }
        else if (strcmp(tag, "NIC") == 0) {
            idx = 1;
        }
        else if (strcmp(tag, "HDD") == 0) {
            idx = 2;
        }
        else {
            fclose(fp);
            return LOAD_ERR_NAME;
        }

        if (fscanf(fp, "%d", &step) != 1 || step <= 0) {
            fclose(fp);
            return LOAD_ERR_FMT;
        }
        if (step > MAX_POINTS) {
            fclose(fp);
            return LOAD_ERR_LIMIT;
        }
        while ((ch = fgetc(fp)) == ' ' || ch == '\t') {}
        if (ch != ',') {
            fclose(fp);
            return LOAD_ERR_FMT;
        }

        if (fscanf(fp, "%f", &val) != 1 || !isfinite(val)) {
            fclose(fp);
            return LOAD_ERR_FMT;
        }
        while ((ch = fgetc(fp)) == ' ' || ch == '\t') {}
        if (ch == ',') {
            need_next = 1;
        }
        else if (ch == '\n' || ch == '\r' || ch == EOF) {
            need_next = 0;
        }
        else {
            fclose(fp);
            return LOAD_ERR_FMT;
        }

        buf[idx].data[step - 1].step = step;
        buf[idx].data[step - 1].exists = 1;
        buf[idx].data[step - 1].raw = val;
        if (step > max_s) {
            max_s = step;
        }
        total++;
    }

    fclose(fp);

    if (total == 0) {
        return LOAD_ERR_EMPTY;
    }
    if (need_next) {
        return LOAD_ERR_FMT;
    }

    for (idx = 0; idx < SUBSYS_NUM; idx++) {
        buf[idx].count = max_s;
        list[idx] = buf[idx];
    }
    *max_steps = max_s;
    return LOAD_OK;
}

int input_user_rows(SubsysData list[SUBSYS_NUM], int* max_steps) {
    SubsysData buf[SUBSYS_NUM] = { { "RPC" },{ "NIC" },{ "HDD" } };
    char word[SUBSYS_NUM][32];
    char* end;
    double num;
    int n, i, c, rc, ch;

    rc = scanf("%d", &n);
    if (rc == EOF) {
        return -1;
    }
    if (rc != 1 || n < 1 || n > MAX_POINTS) {
        while ((ch = getchar()) != '\n' && ch != EOF) {}
        return 0;
    }

    for (i = 0; i < n; i++) {
        rc = scanf("%31s %31s %31s", word[0], word[1], word[2]);
        if (rc == EOF) {
            return -1;
        }
        if (rc != 3) {
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            return 0;
        }
        for (c = 0; c < SUBSYS_NUM; c++) {
            buf[c].data[i].step = i + 1;
            buf[c].data[i].metric = 0.0f;
            buf[c].data[i].err_code = RES_EARLY;
            buf[c].data[i].flag = FLAG_NORMAL;

            if (word[c][0] == '-' && word[c][1] == '\0') {
                buf[c].data[i].exists = 0;
                buf[c].data[i].raw = 0.0f;
            }
            else {
                end = NULL;
                num = strtod(word[c], &end);
                if (end == word[c] || *end != '\0' || !isfinite(num)) {
                    while ((ch = getchar()) != '\n' && ch != EOF) {}
                    return 0;
                }
                buf[c].data[i].exists = 1;
                buf[c].data[i].raw = (float)num;
            }
        }
    }

    for (c = 0; c < SUBSYS_NUM; c++) {
        buf[c].count = n;
        list[c] = buf[c];
    }
    *max_steps = n;
    return 1;
}

int compute_ln_diff(float cur, float base, float* result) {
    float div, val;

    if (!isfinite(cur) || !isfinite(base)) {
        return RES_INVALID;
    }
    if (fabsf(base) < EPS_LIMIT) {
        return RES_DIV0;
    }
    div = cur / base;
    if (!isfinite(div)) {
        return RES_INVALID;
    }
    if (div <= 0.0f) {
        return RES_NEG_LOG;
    }
    val = logf(div);
    if (!isfinite(val)) {
        return RES_INVALID;
    }
    *result = val;
    return RES_OK;
}

int get_point_flag(int err_code, float metric, float low, float high) {
    if (err_code == RES_EARLY) {
        return FLAG_NORMAL;
    }
    if (err_code == RES_EMPTY) {
        return FLAG_GAP;
    }
    if (err_code != RES_OK) {
        return FLAG_ERROR;
    }
    return (metric < low || metric > high) ? FLAG_ALARM : FLAG_NORMAL;
}

int calc_subsys_metrics(SubsysData* s, int lag, float low, float high) {
    int i, errors = 0;

    for (i = 0; i < s->count; i++) {
        if (!s->data[i].exists) {
            s->data[i].err_code = RES_EMPTY;
            s->data[i].metric = 0.0f;
        }
        else if (i < lag) {
            s->data[i].err_code = RES_EARLY;
            s->data[i].metric = 0.0f;
        }
        else if (!s->data[i - lag].exists) {
            s->data[i].err_code = RES_EMPTY;
            s->data[i].metric = 0.0f;
        }
        else {
            s->data[i].err_code = compute_ln_diff(
                s->data[i].raw,
                s->data[i - lag].raw,
                &s->data[i].metric);
            if (s->data[i].err_code != RES_OK) {
                errors++;
            }
        }
        s->data[i].flag = get_point_flag(
            s->data[i].err_code, s->data[i].metric, low, high);
    }
    return errors;
}

int check_one_alarm(int f0, int f1, int f2) {
    int a0 = (f0 == FLAG_ALARM), a1 = (f1 == FLAG_ALARM), a2 = (f2 == FLAG_ALARM);
    int n0 = (f0 == FLAG_NORMAL), n1 = (f1 == FLAG_NORMAL), n2 = (f2 == FLAG_NORMAL);

    return (a0 && n1 && n2) || (n0 && a1 && n2) || (n0 && n1 && a2);
}

int collect_events(const SubsysData list[SUBSYS_NUM], int max_steps, EventRecord events[]) {
    int t, c, total = 0;
    int fl[SUBSYS_NUM];
    float q_val;

    for (t = 0; t < max_steps && total < MAX_EVENTS; t++) {
        for (c = 0; c < SUBSYS_NUM; c++) {
            fl[c] = list[c].data[t].flag;
        }
        if (check_one_alarm(fl[0], fl[1], fl[2])) {
            q_val = 0.0f;
            for (c = 0; c < SUBSYS_NUM; c++) {
                if (fl[c] == FLAG_ALARM) {
                    q_val = list[c].data[t].metric;
                    break;
                }
            }
            events[total].moment = t + 1;
            events[total].kind = 1;
            events[total].val = q_val;
            total++;
        }
    }
    return total;
}

void show_input_data(const SubsysData list[SUBSYS_NUM], int max_steps) {
    int i, j;

    for (i = 0; i < SUBSYS_NUM; i++) {
        printf("  %s (%d): ", list[i].name, list[i].count);
        for (j = 0; j < max_steps; j++) {
            if (list[i].data[j].exists) {
                printf("[t=%d: %.2f] ", j + 1, list[i].data[j].raw);
            }
            else {
                printf("[t=%d: ---] ", j + 1);
            }
        }
        puts("");
    }
    puts("");
}

void show_event_log(const EventRecord events[], int ev_count) {
    int i;

    puts("\nЖурнал событий:");
    if (ev_count == 0) {
        puts("Событий не обнаружено.");
    }
    else {
        for (i = 0; i < ev_count; i++) {
            printf("Момент %d, тип %d, показатель Q: %+.5f\n",
                events[i].moment, events[i].kind, events[i].val);
        }
    }
}

void build_full_report(SubsysData list[SUBSYS_NUM], int max_steps, int lag,
    float low, float high, EventRecord events[], int* ev_count) {
    const char* labels[4] = { "НОРМА", "ТРЕВОГА", "ОШИБКА", "ПРОПУСК" };
    int idx, i, t, f0, f1, f2;
    int err_sum = 0;
    int found;

    for (idx = 0; idx < SUBSYS_NUM; idx++) {
        err_sum += calc_subsys_metrics(&list[idx], lag, low, high);
    }
    found = collect_events(list, max_steps, events);
    *ev_count = found;

    printf("\n=== ОТЧЁТ (отсчетов: %d, шаг k = %d, границы [%.2f; %.2f]) ===\n",
        max_steps, lag, low, high);
    for (idx = 0; idx < SUBSYS_NUM; idx++) {
        printf("\nПодсистема %s (%d изм.):\n", list[idx].name, list[idx].count);
        puts("No   Время  X[i]     X[i-k]   Q[i]             Статус");
        for (i = 0; i < list[idx].count; i++) {
            printf("%-4d %-6d ", i + 1, list[idx].data[i].step);
            if (list[idx].data[i].exists) {
                printf("%-8.2f ", list[idx].data[i].raw);
            }
            else {
                printf("%-8s ", "---");
            }
            if (i >= lag && list[idx].data[i - lag].exists) {
                printf("%-8.2f ", list[idx].data[i - lag].raw);
            }
            else {
                printf("%-8s ", "---");
            }

            if (list[idx].data[i].err_code == RES_EARLY) {
                printf("%-16s ", "--- (i < k)");
            }
            else if (list[idx].data[i].err_code == RES_EMPTY) {
                printf("%-16s ", "ПРОПУСК");
            }
            else if (list[idx].data[i].err_code == RES_DIV0) {
                printf("%-16s ", "ОШИБКА (/0)");
            }
            else if (list[idx].data[i].err_code == RES_NEG_LOG) {
                printf("%-16s ", "ОШИБКА (ln<=0)");
            }
            else if (list[idx].data[i].err_code == RES_INVALID) {
                printf("%-16s ", "ОШИБКА (NaN)");
            }
            else {
                printf("%-+16.5f ", list[idx].data[i].metric);
            }
            puts(labels[list[idx].data[i].flag]);
        }
    }

    puts("\nСводка по отсчетам:\nВремя  RPC         NIC         HDD         Инцидент");
    for (t = 0; t < max_steps; t++) {
        f0 = list[0].data[t].flag;
        f1 = list[1].data[t].flag;
        f2 = list[2].data[t].flag;
        printf("%-6d %-11s %-11s %-11s %s\n",
            t + 1, labels[f0], labels[f1], labels[f2],
            check_one_alarm(f0, f1, f2) ? "ДА" : "нет");
    }

    printf("\nОшибок вычисления Q: %d\n", err_sum);
    show_event_log(events, found);
    puts("");
}
