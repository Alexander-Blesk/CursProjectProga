# Курсовой проект: Контроль облачной инфраструктуры

## Контрольная точка 3 (КТ3) — Чтение телеметрии из файла

### Назначение и параметры варианта 6

Консольная программа на языке C (стандарт C99) считывает телеметрию подсистем облачной инфраструктуры (`RPC`, `NIC`, `HDD`) из текстового файла `TEST.txt`, восстанавливает временные ряды с учётом пропусков, вычисляет логарифмический показатель динамики $Q$, классифицирует состояние каждой подсистемы относительно границ нормы $[L_{\min}; L_{\max}]$ и регистрирует инциденты.

| Параметр задания | Значение (Вариант 6) |
| :--- | :--- |
| **Подсистемы** | `RPC` (удалённый вызов процедур), `NIC` (сетевой интерфейс), `HDD` (диск) |
| **Формат записи во входном файле** | `K,T,X` (`подсистема,время,значение`), разделитель — запятая `,` |
| **Особенность данных** | Допускаются пропуски замеров (отсутствующие записи помечаются как `ПРОПУСК`) |
| **Время $T$** | Номер отсчёта (`step >= 1`) |
| **Показатель $Q$** | $Q[i] = \ln\left(\dfrac{X[i]}{X[i - k]}\right), \quad i \ge k,\; X[i] > 0,\; \vert{}X[i - k]\vert{} \ge 10^{-6}$ |
| **Правило состояния** | `ТРЕВОГА`, если $Q[i] < L_{\min}$ или $Q[i] > L_{\max}$; `НОРМА` — в пределах границ; `ОШИБКА` — при сбое формулы; `ПРОПУСК` — при отсутствии данных |
| **Правило инцидента** | Ровно одна подсистема в состоянии `ТРЕВОГА`, две другие — в состоянии `НОРМА` |
| **Базовые параметры** | $k = 3$, границы нормы $[-1.50;\; 20.00]$ |

Подготовленный файл `TEST.txt` (вариант 6, 13 записей с пропусками для `NIC` на $t = 4$ и `HDD` на $t = 2$):

```text
RPC,1,45.5
RPC,2,46.0
RPC,3,46.5
RPC,4,47.0
RPC,5,52.9
NIC,1,55.6
NIC,2,53.6
NIC,3,57.0
NIC,5,53.0
HDD,1,33.9
HDD,3,32.4
HDD,4,31.6
HDD,5,30.9
```

---

## 1. Чтение телеметрии из файла и обработка ошибок

Загрузка файла реализована в отдельной функции `load_text_file(path, sys, &next_steps)`:

1. Чтение ведётся во временный массив `buf[3]` (`SubsysData`), поэтому при любой ошибке текущие данные в программе не повреждаются.
2. Записи `K,T,X` считываются последовательно до `EOF` (поддерживаются как построчный формат, так и несколько записей через запятую).
3. Каждая запись направляется в соответствующую подсистему: `"RPC"` $\rightarrow$ `buf[0]`, `"NIC"` $\rightarrow$ `buf[1]`, `"HDD"` $\rightarrow$ `buf[2]`, и размещается в ячейке `step - 1` с флагом `exists = 1`.
4. Незаполненные ячейки остаются с `exists = 0` и автоматически обрабатываются как `ПРОПУСК`.

| Код возврата | Константа | Обрабатываемая ситуация |
| :---: | :--- | :--- |
| `0` | `LOAD_OK` | Файл прочитан успешно |
| `1` | `LOAD_ERR_OPEN` | Не удалось открыть файл (`fopen == NULL`) |
| `2` | `LOAD_ERR_EMPTY` | Пустой файл (0 записей) |
| `3` | `LOAD_ERR_FMT` | Некорректная запись (`K,T,X` без запятой, не число, `step <= 0`, `NaN`/`Inf`, висящая запятая) |
| `4` | `LOAD_ERR_NAME` | Неизвестный код подсистемы (допустимы только `RPC`, `NIC`, `HDD`) |
| `5` | `LOAD_ERR_LIMIT` | Превышен лимит отсчётов (`step > MAX_POINTS = 100`) |

---
### Блок-схема

<img width="762" height="707" alt="image" src="https://github.com/user-attachments/assets/52a04055-55ec-4a09-9d65-db68dfe9002a" />

Ссылка на блок-схему: <a href="https://viewer.diagrams.net/?tags=%7B%7D&lightbox=1&viewer-ui=classic&highlight=0000ff&edit=_blank&layers=1&nav=1&dark=auto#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" target="_blank">КТ3</a>

## 2. Интеграция с расчётом без дублирования логики

Данные из файла `TEST.txt` через `load_text_file` записываются в тот же массив `SubsysData sys[3]` (`Point`: `step`, `exists`, `raw`, `metric`, `err_code`, `flag`), что и встроенный набор (`load_demo_v6`) или ручной ввод (`input_user_rows`). Весь дальнейший анализ выполняют единые расчётные функции:

- `calc_subsys_metrics` $\rightarrow$ `compute_ln_diff` — расчёт $Q$ с защитой от `/0`, $\ln \le 0$, `NaN` и пропусков;
- `get_point_flag` — классификация точки по границам `[low; high]`;
- `check_one_alarm`, `collect_events` — поиск инцидентов и запись в `EventRecord { moment, kind, val }`;
- `build_full_report` — расчёт и вывод итоговых таблиц, `show_event_log` — вывод журнала событий, `show_input_data` — вывод исходных рядов.

---

## 3. Тестирование на контрольном и ошибочных файлах

### 3.1. Прогон на файле `TEST.txt` ($k = 3$, границы $[-1.50;\; 20.00]$)

```text
Анализ телеметрии облачной инфраструктуры (вариант 6)
Подсистемы: RPC, NIC, HDD | Показатель: Q[i] = ln(X[i] / X[i - k])

Состояние: не загружено | Отсчетов: 0 | Шаг k = 3 | Границы: [-1.50; 20.00]
1 - Загрузить набор варианта 6 (5 отсчетов)
2 - Ручной ввод данных (RPC NIC HDD или '-' при пропуске)
3 - Изменить шаг k
4 - Изменить границы нормы [Lmin; Lmax]
5 - Выполнить анализ и вывести отчёт
6 - Вывести журнал событий
7 - Вывести исходные данные
8 - Загрузить из файла TEST.txt (формат: K,T,X)
0 - Выход
> Команда: 8

Введите имя файла (например, TEST.txt): TEST.txt
[OK] Файл 'TEST.txt' загружен (отсчетов до 5):
  RPC (5): [t=1: 45.50] [t=2: 46.00] [t=3: 46.50] [t=4: 47.00] [t=5: 52.90]
  NIC (5): [t=1: 55.60] [t=2: 53.60] [t=3: 57.00] [t=4: ---] [t=5: 53.00]
  HDD (5): [t=1: 33.90] [t=2: ---] [t=3: 32.40] [t=4: 31.60] [t=5: 30.90]

> Команда: 5

=== ОТЧЁТ (отсчетов: 5, шаг k = 3, границы [-1.50; 20.00]) ===

Подсистема RPC (5 изм.):
No   Время  X[i]     X[i-k]   Q[i]             Статус
1    1      45.50    ---      --- (i < k)      НОРМА
2    2      46.00    ---      --- (i < k)      НОРМА
3    3      46.50    ---      --- (i < k)      НОРМА
4    4      47.00    45.50    +0.03243         НОРМА
5    5      52.90    46.00    +0.13976         НОРМА

Подсистема NIC (5 изм.):
No   Время  X[i]     X[i-k]   Q[i]             Статус
1    1      55.60    ---      --- (i < k)      НОРМА
2    2      53.60    ---      --- (i < k)      НОРМА
3    3      57.00    ---      --- (i < k)      НОРМА
4    4      ---      55.60    ПРОПУСК          ПРОПУСК
5    5      53.00    53.60    -0.01126         НОРМА

Подсистема HDD (5 изм.):
No   Время  X[i]     X[i-k]   Q[i]             Статус
1    1      33.90    ---      --- (i < k)      НОРМА
2    2      ---      ---      ПРОПУСК          ПРОПУСК
3    3      32.40    ---      --- (i < k)      НОРМА
4    4      31.60    33.90    -0.07026         НОРМА
5    5      30.90    ---      ПРОПУСК          ПРОПУСК

Сводка по отсчетам:
Время  RPC         NIC         HDD         Инцидент
1      НОРМА       НОРМА       НОРМА       нет
2      НОРМА       НОРМА       ПРОПУСК     нет
3      НОРМА       НОРМА       НОРМА       нет
4      НОРМА       ПРОПУСК     НОРМА       нет
5      НОРМА       НОРМА       ПРОПУСК     нет

Ошибок вычисления Q: 0

Журнал событий:
Событий не обнаружено.
```

### 3.2. Проверка обработки ошибочных файлов

| Тест | Содержимое / случай | Реакция программы |
| :--- | :--- | :--- |
| Отсутствующий файл | `missing_123.txt` | `[!] Не удалось открыть файл 'missing_123.txt'.` |
| Пустой файл | `0 байт` | `[!] Файл пуст — записей не найдено.` |
| Неизвестная подсистема | `CPU,1,50.0` | `[!] Неизвестная подсистема (ожидаются RPC, NIC, HDD).` |
| Некорректная запись | `RPC,2,abc` | `[!] Ошибка формата (ожидается K,T,X через запятую).` |

---

## 4. Вывод

Программа считывает файл формата `K,T,X` (`TEST.txt`), распределяет записи по подсистемам `RPC`, `NIC` и `HDD`, корректно обрабатывает пропуски данных и ошибки файла (отсутствие файла, пустой файл, неверный формат, неизвестная подсистема, превышение лимита отсчётов), а расчёт метрики $Q$ и регистрацию инцидентов выполняет без дублирования логики.

---

## 5. Информация о разработчике

- **Студент:** Васянин Александр Сергеевич
- **Год:** 2026
