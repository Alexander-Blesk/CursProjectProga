#pragma once
#ifndef TELEMETRY_H
#define TELEMETRY_H

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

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
#define LOAD_ERR_DUP 6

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

#endif 