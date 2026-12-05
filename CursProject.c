#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <locale.h>
#include <math.h>
#include <float.h>

#define SERIES_CAP 100
#define INCIDENT_CAP 100
#define INITIAL_STEP_K 3
#define INITIAL_L_MIN -1.5f
#define INITIAL_L_MAX 20.0f
#define ZERO_EPS 1e-6f
#define INCIDENT_SINGLE_ALERT 1

typedef enum {
    COMP_RPC = 0,
    COMP_NIC = 1,
    COMP_HDD = 2,
    COMP_COUNT = 3,
    COMP_NONE = -1
} ComponentId;

typedef enum {
    CALC_VALID = 0,
    CALC_NO_PREV = 1,
    CALC_MISSING_DATA = 2,
    CALC_ZERO_DIV = 3,
    CALC_BAD_ARG = 4,
    CALC_NAN_VAL = 5
} CalcCode;

typedef enum {
    STATE_OK = 0,
    STATE_ALERT = 1,
    STATE_FAULT = -1,
    STATE_MISSING = -2
} ComponentState;

typedef enum {
    SRC_EMPTY = 0,
    SRC_VARIANT6 = 1,
    SRC_MANUAL = 2
} DataSource;

typedef enum {
    CMD_EXIT = 0,
    CMD_SET_K = 1,
    CMD_SET_BOUNDS = 2,
    CMD_LOAD_PRESET = 3,
    CMD_MANUAL_INPUT = 4,
    CMD_RUN_ANALYSIS = 5,
    CMD_SHOW_INCIDENTS = 6,
    CMD_SHOW_RAW = 7,
    CMD_INVALID = -1
} MenuCommand;

typedef struct {
    int tick;
    int present;
    float value;
    float q;
    CalcCode code;
    ComponentState state;
} Sample;

typedef struct {
    const char* tag;
    Sample items[SERIES_CAP];
    int len;
} ComponentSeries;

typedef struct {
    int time;
    int type;
    float value;
} Incident;

void flush_stdin_line(void);
void init_components(ComponentSeries comps[COMP_COUNT]);
int fill_variant6_preset(ComponentSeries comps[COMP_COUNT]);
bool parse_telemetry_triple(const char tok[COMP_COUNT][32], int tick, Sample out[COMP_COUNT]);
int read_manual_telemetry(ComponentSeries comps[COMP_COUNT], int cap);
int ask_step_k(int current_k, int max_len, bool has_data);
void ask_bounds(float* l_min, float* l_max);
CalcCode evaluate_log_ratio(float curr_val, float prev_val, float* out_q);
ComponentState classify_sample(CalcCode code, float q, float l_min, float l_max);
int process_component_series(ComponentSeries* series, int step_k, float l_min, float l_max);
bool is_single_fault(ComponentState rpc_st, ComponentState nic_st, ComponentState hdd_st);
int detect_incidents(const ComponentSeries comps[COMP_COUNT], int max_tick, Incident log_buf[]);
const char* state_caption(ComponentState st);
void render_menu(DataSource src, int max_tick, int step_k, float l_min, float l_max, bool analyzed);
int render_raw_series(const ComponentSeries comps[COMP_COUNT], int max_tick);
void render_component_table(const ComponentSeries* series, int step_k);
void render_timeline_summary(const ComponentSeries comps[COMP_COUNT], int max_tick);
void render_incident_table(const Incident log_buf[], int inc_total);

int main(void) {
    ComponentSeries comps[COMP_COUNT];
    Incident incident_log[INCIDENT_CAP];
    DataSource source = SRC_EMPTY;
    int max_tick = 0;
    int step_k = INITIAL_STEP_K;
    float l_min = INITIAL_L_MIN;
    float l_max = INITIAL_L_MAX;
    bool analyzed = false;
    int inc_total = 0;
    int cmd = CMD_INVALID;

    setlocale(LC_ALL, "");
    init_components(comps);

    printf("==========================================================================\n");
    printf("  Контроль динамики телеметрии облачной инфраструктуры  |  Вариант 6\n");
    printf("  Компоненты: RPC / NIC / HDD   |   Формула: Q[i] = ln(X[i] / X[i - k])\n");
    printf("==========================================================================\n\n");

    do {
        int scan_rc = 0;
        render_menu(source, max_tick, step_k, l_min, l_max, analyzed);
        printf("> Выберите команду: ");
        scan_rc = scanf("%d", &cmd);
        if (scan_rc == EOF) {
            printf("\nДостигнут конец потока ввода. Выход из программы.\n");
            break;
        }
        if (scan_rc != 1) {
            flush_stdin_line();
            cmd = CMD_INVALID;
        }

        switch (cmd) {
        case CMD_SET_K: {
            int new_k = ask_step_k(step_k, max_tick, source != SRC_EMPTY);
            if (new_k > 0) {
                step_k = new_k;
                analyzed = false;
            }
            break;
        }

        case CMD_SET_BOUNDS:
            ask_bounds(&l_min, &l_max);
            analyzed = false;
            break;

        case CMD_LOAD_PRESET: {
            int missing = 0;
            max_tick = fill_variant6_preset(comps);
            source = SRC_VARIANT6;
            analyzed = false;
            missing = render_raw_series(comps, max_tick);
            printf("[OK] Загружен контрольный набор Варианта 6 (отсчетов: %d, пропусков: %d).\n\n",
                max_tick, missing);
            break;
        }

        case CMD_MANUAL_INPUT: {
            int new_ticks = read_manual_telemetry(comps, SERIES_CAP);
            if (new_ticks > 0) {
                int missing = 0;
                max_tick = new_ticks;
                source = SRC_MANUAL;
                analyzed = false;
                missing = render_raw_series(comps, max_tick);
                printf("[OK] Принято отсчетов в телеметрию: %d (пропусков: %d).\n\n",
                    max_tick, missing);
            }
            break;
        }

        case CMD_RUN_ANALYSIS: {
            int idx = 0;
            int err_total = 0;
            if (source == SRC_EMPTY) {
                printf("\n[!] Сначала загрузите тестовый набор [3] или введите данные вручную [4].\n\n");
                break;
            }
            for (idx = 0; idx < COMP_COUNT; idx++) {
                err_total += process_component_series(&comps[idx], step_k, l_min, l_max);
            }
            inc_total = detect_incidents(comps, max_tick, incident_log);
            analyzed = true;

            printf("\n==========================================================================\n");
            printf("  ОТЧЕТ ПО АНАЛИЗУ ТЕЛЕМЕТРИИ (отсчетов: %d, шаг k = %d, [%.2f; %.2f])\n",
                max_tick, step_k, l_min, l_max);
            printf("==========================================================================\n");
            for (idx = 0; idx < COMP_COUNT; idx++) {
                render_component_table(&comps[idx], step_k);
            }
            render_timeline_summary(comps, max_tick);
            printf("\n  Всего ошибок вычисления метрики Q: %d\n", err_total);
            render_incident_table(incident_log, inc_total);
            printf("\n");
            break;
        }

        case CMD_SHOW_INCIDENTS:
            if (source == SRC_EMPTY) {
                printf("\n[!] Данные телеметрии еще не загружены.\n\n");
                break;
            }
            if (!analyzed) {
                printf("\n[!] Анализ еще не выполнялся. Выберите пункт [5].\n\n");
                break;
            }
            render_incident_table(incident_log, inc_total);
            printf("\n");
            break;

        case CMD_SHOW_RAW:
            if (source == SRC_EMPTY) {
                printf("\n[!] Исходных рядов нет. Выберите пункт [3] или [4].\n\n");
                break;
            }
            render_raw_series(comps, max_tick);
            break;

        case CMD_EXIT:
            printf("\nРабота программы завершена.\n");
            break;

        default:
            printf("\n[!] Неизвестная команда. Введите число от 0 до 7.\n\n");
            break;
        }
    } while (cmd != CMD_EXIT);

    return 0;
}

void flush_stdin_line(void) {
    int ch = 0;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

void init_components(ComponentSeries comps[COMP_COUNT]) {
    const char* tags[COMP_COUNT] = { "RPC", "NIC", "HDD" };
    int idx = 0;
    int j = 0;

    for (idx = 0; idx < COMP_COUNT; idx++) {
        comps[idx].tag = tags[idx];
        comps[idx].len = 0;
        for (j = 0; j < SERIES_CAP; j++) {
            comps[idx].items[j].tick = j + 1;
            comps[idx].items[j].present = 0;
            comps[idx].items[j].value = 0.0f;
            comps[idx].items[j].q = 0.0f;
            comps[idx].items[j].code = CALC_NO_PREV;
            comps[idx].items[j].state = STATE_OK;
        }
    }
}

int fill_variant6_preset(ComponentSeries comps[COMP_COUNT]) {
    const int pres_rpc[5] = { 1, 1, 1, 1, 1 };
    const float val_rpc[5] = { 45.5f, 46.0f, 46.5f, 47.0f, 52.9f };

    const int pres_nic[5] = { 1, 1, 1, 0, 1 };
    const float val_nic[5] = { 55.6f, 53.6f, 57.0f, 0.0f, 53.0f };

    const int pres_hdd[5] = { 1, 0, 1, 1, 1 };
    const float val_hdd[5] = { 33.9f, 0.0f, 32.4f, 31.6f, 30.9f };

    int i = 0;
    init_components(comps);

    for (i = 0; i < COMP_COUNT; i++) {
        comps[i].len = 5;
    }

    for (i = 0; i < 5; i++) {
        comps[COMP_RPC].items[i].present = pres_rpc[i];
        comps[COMP_RPC].items[i].value = val_rpc[i];

        comps[COMP_NIC].items[i].present = pres_nic[i];
        comps[COMP_NIC].items[i].value = val_nic[i];

        comps[COMP_HDD].items[i].present = pres_hdd[i];
        comps[COMP_HDD].items[i].value = val_hdd[i];
    }

    return 5;
}

bool parse_telemetry_triple(const char tok[COMP_COUNT][32], int tick, Sample out[COMP_COUNT]) {
    int c = 0;
    for (c = 0; c < COMP_COUNT; c++) {
        out[c].tick = tick;
        out[c].q = 0.0f;
        out[c].code = CALC_NO_PREV;
        out[c].state = STATE_OK;

        if (tok[c][0] == '-' && tok[c][1] == '\0') {
            out[c].present = 0;
            out[c].value = 0.0f;
        }
        else {
            char* endptr = NULL;
            double parsed = strtod(tok[c], &endptr);
            if (endptr == tok[c] || *endptr != '\0' || !isfinite(parsed) || fabs(parsed) > FLT_MAX) {
                return false;
            }
            out[c].present = 1;
            out[c].value = (float)parsed;
        }
    }
    return true;
}

int read_manual_telemetry(ComponentSeries comps[COMP_COUNT], int cap) {
    int count = 0;
    int i = 0;
    int c = 0;
    int rc = 0;
    ComponentSeries draft[COMP_COUNT];

    printf("\nВведите число отсчетов (1..%d): ", cap);
    rc = scanf("%d", &count);
    if (rc != 1 || count < 1 || count > cap) {
        flush_stdin_line();
        printf("[!] Ошибка: введите целое число от 1 до %d.\n\n", cap);
        return 0;
    }

    init_components(draft);
    while (i < count) {
        char tok[COMP_COUNT][32];
        Sample parsed_row[COMP_COUNT];

        printf("  Отсчет #%d -> RPC NIC HDD (или '-' для пропуска): ", i + 1);
        rc = scanf("%31s %31s %31s", tok[0], tok[1], tok[2]);
        if (rc == EOF) {
            printf("\n[!] Ввод прерван.\n\n");
            return 0;
        }
        if (rc != 3) {
            flush_stdin_line();
            printf("  [!] Ошибка формата. Укажите 3 значения через пробел.\n");
            continue;
        }

        if (!parse_telemetry_triple(tok, i + 1, parsed_row)) {
            flush_stdin_line();
            printf("  [!] Некорректное число или переполнение. Допускаются числа или '-'.\n");
            continue;
        }

        for (c = 0; c < COMP_COUNT; c++) {
            draft[c].items[i] = parsed_row[c];
        }
        i++;
    }

    for (c = 0; c < COMP_COUNT; c++) {
        draft[c].len = count;
        comps[c] = draft[c];
    }

    return count;
}

int ask_step_k(int current_k, int max_len, bool has_data) {
    int candidate = 0;
    int rc = 0;

    printf("\nТекущий шаг сравнения: k = %d\n", current_k);
    printf("Введите новое значение k (1..%d): ", SERIES_CAP - 1);
    rc = scanf("%d", &candidate);
    if (rc != 1 || candidate < 1 || candidate >= SERIES_CAP) {
        flush_stdin_line();
        printf("[!] Некорректное значение k. Оставлено k = %d.\n\n", current_k);
        return 0;
    }

    printf("[OK] Установлен шаг сравнения k = %d.\n", candidate);
    if (has_data && candidate >= max_len) {
        printf("     Внимание: при k >= %d ни один отсчет не будет вычислен.\n", max_len);
    }
    printf("\n");
    return candidate;
}

void ask_bounds(float* l_min, float* l_max) {
    float new_min = 0.0f;
    float new_max = 0.0f;
    int rc = 0;

    printf("\nТекущие границы нормы: [%.2f; %.2f]\n", *l_min, *l_max);
    printf("Введите новые границы Lmin и Lmax через пробел: ");
    rc = scanf("%f %f", &new_min, &new_max);
    if (rc != 2 || new_min >= new_max) {
        flush_stdin_line();
        printf("[!] Ошибка: введите два числа, где Lmin < Lmax. Границы не изменены.\n\n");
        return;
    }

    *l_min = new_min;
    *l_max = new_max;
    printf("[OK] Новые границы нормы: [%.2f; %.2f]\n\n", *l_min, *l_max);
}

CalcCode evaluate_log_ratio(float curr_val, float prev_val, float* out_q) {
    float ratio = 0.0f;
    float res = 0.0f;

    *out_q = 0.0f;

    if (!isfinite(curr_val) || !isfinite(prev_val)) {
        return CALC_NAN_VAL;
    }

    if (fabsf(prev_val) < ZERO_EPS) {
        return CALC_ZERO_DIV;
    }

    ratio = curr_val / prev_val;
    if (!isfinite(ratio)) {
        return CALC_NAN_VAL;
    }

    if (ratio <= 0.0f) {
        return CALC_BAD_ARG;
    }

    res = logf(ratio);
    if (!isfinite(res)) {
        return CALC_NAN_VAL;
    }

    *out_q = res;
    return CALC_VALID;
}

ComponentState classify_sample(CalcCode code, float q, float l_min, float l_max) {
    if (code == CALC_NO_PREV) {
        return STATE_OK;
    }
    if (code == CALC_MISSING_DATA) {
        return STATE_MISSING;
    }
    if (code != CALC_VALID) {
        return STATE_FAULT;
    }
    if (q < l_min || q > l_max) {
        return STATE_ALERT;
    }
    return STATE_OK;
}

int process_component_series(ComponentSeries* series, int step_k, float l_min, float l_max) {
    int i = 0;
    int faults = 0;

    for (i = 0; i < series->len; i++) {
        if (!series->items[i].present) {
            series->items[i].code = CALC_MISSING_DATA;
            series->items[i].q = 0.0f;
        }
        else if (i < step_k) {
            series->items[i].code = CALC_NO_PREV;
            series->items[i].q = 0.0f;
        }
        else if (!series->items[i - step_k].present) {
            series->items[i].code = CALC_MISSING_DATA;
            series->items[i].q = 0.0f;
        }
        else {
            series->items[i].code = evaluate_log_ratio(
                series->items[i].value,
                series->items[i - step_k].value,
                &series->items[i].q);
            if (series->items[i].code != CALC_VALID) {
                faults++;
            }
        }
        series->items[i].state = classify_sample(
            series->items[i].code, series->items[i].q, l_min, l_max);
    }

    return faults;
}

bool is_single_fault(ComponentState rpc_st, ComponentState nic_st, ComponentState hdd_st) {
    bool a1 = (rpc_st == STATE_ALERT);
    bool a2 = (nic_st == STATE_ALERT);
    bool a3 = (hdd_st == STATE_ALERT);

    bool ok1 = (rpc_st == STATE_OK);
    bool ok2 = (nic_st == STATE_OK);
    bool ok3 = (hdd_st == STATE_OK);

    return (a1 && ok2 && ok3) || (ok1 && a2 && ok3) || (ok1 && ok2 && a3);
}

int detect_incidents(const ComponentSeries comps[COMP_COUNT], int max_tick, Incident log_buf[]) {
    int t = 0;
    int total = 0;

    for (t = 0; t < max_tick && total < INCIDENT_CAP; t++) {
        int c = 0;
        ComponentState st[COMP_COUNT];

        for (c = 0; c < COMP_COUNT; c++) {
            st[c] = comps[c].items[t].state;
        }

        if (is_single_fault(st[COMP_RPC], st[COMP_NIC], st[COMP_HDD])) {
            float alert_q = 0.0f;
            for (c = 0; c < COMP_COUNT; c++) {
                if (st[c] == STATE_ALERT) {
                    alert_q = comps[c].items[t].q;
                    break;
                }
            }
            log_buf[total].time = t + 1;
            log_buf[total].type = INCIDENT_SINGLE_ALERT;
            log_buf[total].value = alert_q;
            total++;
        }
    }

    return total;
}

const char* state_caption(ComponentState st) {
    if (st == STATE_ALERT) {
        return "Тревога";
    }
    if (st == STATE_FAULT) {
        return "Ошибка";
    }
    if (st == STATE_MISSING) {
        return "Пропуск";
    }
    return "Норма";
}

void render_menu(DataSource src, int max_tick, int step_k, float l_min, float l_max, bool analyzed) {
    const char* src_name = "Не задан";
    if (src == SRC_VARIANT6) {
        src_name = "Вариант 6";
    }
    else if (src == SRC_MANUAL) {
        src_name = "Ручной ввод";
    }

    printf("+------------------------------------------------------------------------+\n");
    printf("| Источник: %-11s | Отсч.: %-2d | k = %-2d | [%.2f; %.2f] | %-7s |\n",
        src_name, max_tick, step_k, l_min, l_max, analyzed ? "Готово" : "Не расч");
    printf("+------------------------------------------------------------------------+\n");
    printf("  [1] Задать шаг сравнения k\n");
    printf("  [2] Настроить диапазон нормы [Lmin; Lmax]\n");
    printf("  [3] Загрузить контрольный набор Варианта 6 (5 отсчетов)\n");
    printf("  [4] Ввести данные вручную с клавиатуры\n");
    printf("  [5] Выполнить расчет и выявить инциденты\n");
    printf("  [6] Показать журнал инцидентов\n");
    printf("  [7] Показать исходные значения рядов\n");
    printf("  [0] Выход из программы\n");
}

int render_raw_series(const ComponentSeries comps[COMP_COUNT], int max_tick) {
    int c = 0;
    int t = 0;
    int missing_count = 0;

    printf("\n+------------------------------------------------------------------------+\n");
    printf("|                    ИСХОДНЫЕ ДАННЫЕ ТЕЛЕМЕТРИИ                          |\n");
    printf("+------------------------------------------------------------------------+\n");
    for (c = 0; c < COMP_COUNT; c++) {
        printf("  %-3s: ", comps[c].tag);
        for (t = 0; t < max_tick; t++) {
            if (comps[c].items[t].present) {
                printf("[t=%d: %6.2f] ", t + 1, comps[c].items[t].value);
            }
            else {
                printf("[t=%d:   --- ] ", t + 1);
                missing_count++;
            }
        }
        printf("\n");
    }
    printf("\n");
    return missing_count;
}

void render_component_table(const ComponentSeries* series, int step_k) {
    int i = 0;

    printf("\n  Компонент %s:\n", series->tag);
    printf("  +-------+----------+----------+------------------+----------+\n");
    printf("  | Отсч. |   X[i]   |  X[i-k]  |       Q[i]       |  Статус  |\n");
    printf("  +-------+----------+----------+------------------+----------+\n");
    for (i = 0; i < series->len; i++) {
        printf("  |  %-4d | ", series->items[i].tick);

        if (series->items[i].present) {
            printf("%8.2f | ", series->items[i].value);
        }
        else {
            printf("   ---   | ");
        }

        if (i >= step_k && series->items[i - step_k].present) {
            printf("%8.2f | ", series->items[i - step_k].value);
        }
        else {
            printf("   ---   | ");
        }

        if (series->items[i].code == CALC_NO_PREV) {
            printf("%-16s | ", "--- (i <= k)");
        }
        else if (series->items[i].code == CALC_MISSING_DATA) {
            printf("%-16s | ", "Пропуск (нет д.)");
        }
        else if (series->items[i].code == CALC_ZERO_DIV) {
            printf("%-16s | ", "Ошибка (/0)");
        }
        else if (series->items[i].code == CALC_BAD_ARG) {
            printf("%-16s | ", "Ошибка (ln<=0)");
        }
        else if (series->items[i].code == CALC_NAN_VAL) {
            printf("%-16s | ", "Ошибка (NaN)");
        }
        else {
            printf("%+16.5f | ", series->items[i].q);
        }

        printf("%-8s |\n", state_caption(series->items[i].state));
    }
    printf("  +-------+----------+----------+------------------+----------+\n");
}

void render_timeline_summary(const ComponentSeries comps[COMP_COUNT], int max_tick) {
    int t = 0;

    printf("\n  Сводка состояний по отсчетам (инцидент = ровно один тревога, два норма):\n");
    printf("  +-------+----------+----------+----------+----------+\n");
    printf("  | Отсч. |   RPC    |   NIC    |   HDD    | Инцидент |\n");
    printf("  +-------+----------+----------+----------+----------+\n");
    for (t = 0; t < max_tick; t++) {
        ComponentState s0 = comps[COMP_RPC].items[t].state;
        ComponentState s1 = comps[COMP_NIC].items[t].state;
        ComponentState s2 = comps[COMP_HDD].items[t].state;
        printf("  |  %-4d | %-8s | %-8s | %-8s |   %-6s |\n",
            t + 1,
            state_caption(s0),
            state_caption(s1),
            state_caption(s2),
            is_single_fault(s0, s1, s2) ? "Да" : "Нет");
    }
    printf("  +-------+----------+----------+----------+----------+\n");
}

void render_incident_table(const Incident log_buf[], int inc_total) {
    int i = 0;

    printf("\n  Журнал инцидентов (Incident { time, type, value }):\n");
    if (inc_total == 0) {
        printf("  -> Инцидентов не зарегистрировано.\n");
        return;
    }

    printf("  +-------+-----+----------------+\n");
    printf("  | time  |type |     value      |\n");
    printf("  +-------+-----+----------------+\n");
    for (i = 0; i < inc_total; i++) {
        printf("  |  %-4d |  %-2d | %+14.5f |\n",
            log_buf[i].time,
            log_buf[i].type,
            log_buf[i].value);
    }
    printf("  +-------+-----+----------------+\n");
}
