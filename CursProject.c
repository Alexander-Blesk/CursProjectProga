#include "telemetry.h"

#include <stdio.h>
#include <locale.h>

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
            else if (status == LOAD_ERR_DUP) {
                puts("[!] Обнаружен дубликат записи (подсистема, шаг).\n");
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