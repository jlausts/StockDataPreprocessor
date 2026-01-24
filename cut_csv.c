#include <stdio.h>
#include <dirent.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <string.h>

#define MIN_PRICE 0.000001f
#define MAX_PRICE_CHANGE 10
#define MIN_PRICE_CHANGE 0.01f

// #define MIN_PRICE_COUNT (390 * 20) // one month
// #define MAX_MINUTE_GAP (390*10) // 10 trading days

#define MAX_OPEN_CLOSE_DIFF 5.0f
#define OUTPUT_STOCKS_CLOSE "cut_stocks/close/"
#define OUTPUT_STOCKS_OPEN "cut_stocks/open/"
#define OUTPUT_STOCKS_TS "cut_stocks/ts/"
#define STOCKS_DIR "tradable_stocks/"
#define TRADABLE_DAYS_FILE "tradableDays.bin"
#define MAX_DAYS 65500
#define MAX_MINUTES (MAX_DAYS * 390)
#define MAX_BUF (235723948)
#define START_HOUR 9
#define START_MINUTE 30
#define END_HOUR 16

typedef struct __attribute((packed))
{
    uint16_t year;
    uint8_t month;
    uint8_t day;
} Day;

typedef struct __attribute((packed))
{
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint16_t year;
} TS;

typedef struct
{
    TS ts[MAX_MINUTES];
    float open[MAX_MINUTES];
    int32_t unix_ts[MAX_MINUTES];
} Filled;

Filled filled;
Day tradable_days[MAX_DAYS];
float open[MAX_MINUTES];
float close[MAX_MINUTES];
TS ts[MAX_MINUTES];
int32_t unix_from_file[MAX_MINUTES];
char buf[MAX_BUF];


// print timestamp
void pts(TS *t, const char end)
{
    printf("%d-%d-%d %d:%d%c", t->year, t->month, t->day, t->hour, t->minute, end);
}

int32_t to_unix(const TS *const t)
{
    struct tm tm = {0};

    tm.tm_year = (int)t->year - 1900;
    tm.tm_mon  = (int)t->month - 1;
    tm.tm_mday = (int)t->day;
    tm.tm_hour = (int)t->hour;
    tm.tm_min  = (int)t->minute;
    tm.tm_isdst = 0;

    return (int32_t)timegm(&tm);
}

static inline bool ts_wrong(const TS *const now, const TS *const later)
{
    if (now->year != later->year)
        return now->year > later->year;
    if (now->month != later->month)
        return now->month > later->month;
    if (now->day != later->day)
        return now->day > later->day;
    if (now->hour != later->hour)
        return now->hour > later->hour;
    return now->minute > later->minute;
}

static inline uint32_t dec2u(const char *p)
{
    return (uint32_t)(p[0] - '0') * 10u + (uint32_t)(p[1] - '0');
}

static inline uint32_t dec4u(const char *p)
{
    return (uint32_t)(p[0] - '0') * 1000u +
           (uint32_t)(p[1] - '0') * 100u +
           (uint32_t)(p[2] - '0') * 10u +
           (uint32_t)(p[3] - '0');
}

/* s points to start of line: "YYYY-MM-DD HH:MM:SS,..." */
static inline void parse_ts_fields(const char *s, TS *t)
{
    t->year = (uint16_t)dec4u(s);
    t->month = (uint8_t)dec2u(s + 5);
    t->day = (uint8_t)dec2u(s + 8);
    t->hour = (uint8_t)dec2u(s + 11);
    t->minute = (uint8_t)dec2u(s + 14);
}

static inline int count_commas(const char *const line)
{
    int c = 0;
    for (int i = 0; i < 100 && line[i] != '\n'; ++i)
        if (line[i] == ',')
            ++c;
    return c;
}

void read_csv_to_buf(const char *fname, size_t *len)
{
    static FILE *fp;
    fp = fopen(fname, "r");
    fseek(fp, 0, SEEK_END);
    *len = ftell(fp);
    rewind(fp);
    if (*len != fread(buf, 1, *len, fp))
        printf("%s did not read enough\n", fname);
    fclose(fp);
    buf[*len] = '\0';
}

int parse_open_close_and_ts_FINE(const size_t len, size_t *num_minutes, const char *const stock)
{
    const char *p;
    const char *end;
    size_t minute;
    TS *previous_ts;
    previous_ts = ts + 1;
    previous_ts->year = 0;

    p = buf;
    end = buf + len;
    minute = 0;
    int min_price_count = 0;

    int k = 0;

    while (p < end)
    {
        char *q;

        if ((size_t)(end - p) < 20u) break;

        // 2025-10-06 19:31:00
        if (p[4] != '-' || p[7] != '-' || p[10] != ' ' || p[13] != ':' || p[16] != ':')
        {   
            printf("bad timestamp %s\n", stock);
            for (int i = -100; i < 100; ++i) printf("%c", *(p+i));
            puts("");
            return -11;
        }
        parse_ts_fields(p, &ts[minute]);
        unix_from_file[minute] = to_unix(&ts[minute]);

        // timestamp went backwards
        if (ts_wrong(previous_ts, ts + minute))
        {
            continue;
            printf("\nbackwards %s\n", stock);
            for (int i = -70; i < 70; ++i) printf("%c", *(p+i));
            puts("");
            return -1;
        }

        // wrong number of commas
        if (count_commas(p) != 5)
        {           
            printf("\nwrong comma count %s %d\n", stock, count_commas(p));
            for (int i = -70; i < 70; ++i)
                printf("%c", *(p+i));
            return -13;
        }


        p += 19;
        previous_ts = ts + minute;
        // comma where it shouldnt be.
        if (*p != ',')
        {           
            printf("\nbad comma %s\n", stock);
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -2;
        }

        p++;
        open[minute] = strtof(p, &q);
        if (q == p)
        {
            printf("\nbad comma %s\n", stock);
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -3;
        }

        // comma where it shouldnt be.
        p = q;
        if (p >= end || *p != ',') 
        {
            printf("\nbad comma %s\n", stock);
            return -4;
        }

        // comma where it shouldnt be.
        p++;
        if (p >= end) 
        {
            printf("\nbad comma %s\n", stock);
            return -5;
        }
        while (p < end && *p != ',') p++;

        // comma where it shouldnt be.
        if (p >= end) 
        {
            printf("\nbad comma %s\n", stock);
            return -6;
        }

        // comma where it shouldnt be.
        p++;
        while (p < end && *p != ',') p++;
        if (p >= end)
        {
            printf("\nbad comma %s\n", stock);
            return -7;
        }

        p++;
        close[minute] = strtof(p, &q);
        
        // comma where it shouldnt be.
        if (q == p)
        {
            printf("\nbad comma %s ", stock);
            for (int i = -40; i < 20; ++i) printf("%c", *(p+i));
            puts("");
            return -8;
        }

        if (fabsf(1 - open[minute] / close[minute]) > MAX_OPEN_CLOSE_DIFF && open[minute] > 2 && close[minute] > 2)
        {
            printf("\nopen close large difference %s %f %f  ", stock, open[minute], close[minute]);
            pts(&ts[minute], '\n');
            puts("");
            return -9;
        }

        // price change too high
        // if (minute > 0)
        // {
        //     const float change = open[minute] / open[minute-1];
        //     if (change > MAX_PRICE_CHANGE || change < MIN_PRICE_CHANGE)
        //     {
        //         printf("%s ", stock);
        //         pts(&ts[minute], ' ');
        //         printf(" final: %f initial: %f\n", open[minute], open[minute-1]);
        //         return -9;
        //     }
        // }

        // constrain to non-zero prices.
        if (open[minute] < MIN_PRICE)
            open[minute] = MIN_PRICE;

        p = q;
        minute++;

        while (p < end && *p != '\n') p++;
        if (p < end && *p == '\n') p++;
    }

    *num_minutes = minute;
    return 0;
}


int parse_open_close_and_ts(const size_t len, size_t *num_minutes, const char *const stock)
{
    const char *p;
    const char *end;
    size_t minute;
    TS *previous_ts;
    previous_ts = ts + 1;
    previous_ts->year = 0;

    p = buf;
    end = buf + len;
    minute = 0;
    int min_price_count = 0;

    int k = 0;

    while (p < end)
    {
        char *q;

        if ((size_t)(end - p) < 20u) break;
        parse_ts_fields(p, &ts[minute]);
        unix_from_file[minute] = to_unix(&ts[minute]);
        p += 19;
        previous_ts = ts + minute;
        p++;
        open[minute] = strtof(p, &q);
        p = q;
        p++;
        while (p < end && *p != ',') p++;
        p++;
        while (p < end && *p != ',') p++;
        p++;
        close[minute] = strtof(p, &q);

        if (fabsf(1 - open[minute] / close[minute]) > MAX_OPEN_CLOSE_DIFF && open[minute] > 2 && close[minute] > 2)
        {
            printf("\nopen close large difference %s ", stock);
            pts(&ts[minute], ' ');
            printf("%f %f  ", open[minute], close[minute]);
            puts("");
            return -9;
        }


        // constrain to non-zero prices.
        if (open[minute] < MIN_PRICE)
            open[minute] = MIN_PRICE;

        p = q;
        minute++;

        while (p < end && *p != '\n') p++;
        if (p < end && *p == '\n') p++;
    }

    *num_minutes = minute;
    return 0;
}


void save_arr(const char *const stock, const size_t start_index, 
    const size_t num_minutes, const void *const arr, const size_t element_size, const char *const folder)
{
    static char file[128];
    const int n = snprintf(file, sizeof(file), "%s%s", folder, stock);
    if (n < 0 || (size_t)n >= sizeof(file))
    {
        fprintf(stderr, "%s", file);
        return;
    }

    FILE *fp = fopen(file, "wb");
    if (fp == NULL)
    {
        perror("fopen(open)");
        fprintf(stderr, "%s", file);
        return;
    }

    const size_t wrote = fwrite(arr, element_size, num_minutes, fp);
    if (wrote != num_minutes)
    {
        perror("fwrite(open)");
        fprintf(stderr, "%s", file);
    }

    fclose(fp);
}

void save(const char *const stock, const size_t start_index, const size_t num_minutes)
{
    save_arr(stock, start_index, num_minutes, (void*) open, sizeof(open[0]), OUTPUT_STOCKS_OPEN);
    save_arr(stock, start_index, num_minutes, (void*) close, sizeof(close[0]), OUTPUT_STOCKS_CLOSE);
    save_arr(stock, start_index, num_minutes, (void*) unix_from_file, sizeof(unix_from_file[0]), OUTPUT_STOCKS_TS);
}

void process_stock(const char *const folder_name, const char const* stock, size_t num_minutes, size_t start_index, size_t file_len)
{
    static char file[1024];
    sprintf(file, "%s%s", folder_name, stock);
    read_csv_to_buf(file, &file_len);

    int val = parse_open_close_and_ts(file_len, &num_minutes, stock);
    if (val)
    {
        return;
        printf("stock: %s exit code from parse_open_close_and_ts %d\n", stock, val);
    }
    
    // save(stock, start_index, num_minutes);  
}

int main()
{
    size_t num_tradable_days, num_minutes, file_len, start_index;

    // FILE *fp = fopen("tradable_unix", "wb");
    // fwrite(filled.unix_ts, 1, sizeof(filled.unix_ts), fp);
    // fclose(fp);

    DIR *dir = opendir(STOCKS_DIR);
    struct dirent *ent;
    int i = 0, c = 0;
    while((ent = readdir(dir)) != NULL)
    {
        if (ent->d_name[0] == '.') continue; 

        ++c;
        if (++i > 9)
        {
            printf("%d %s     \r", c, ent->d_name);
            fflush(stdout);
            i = 0;
        }

        // if (strcmp("FEDU.csv", ent->d_name))
        //     continue;
        if (c < 8640) continue;
        // printf("%s\n", ent->d_name);
        process_stock(STOCKS_DIR, ent->d_name, num_minutes, start_index, file_len);
    }

    puts("\nDone.");
    return EXIT_SUCCESS;
}

