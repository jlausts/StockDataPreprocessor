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
#define OUTPUT_STOCKS_DIR "stocks/ffilled/"
#define OUTPUT_STOCKS_TS_DIR "stocks/ts/"
#define STOCKS_DIR "all_stocks/"
#define TRADABLE_DAYS_FILE "tradableDays.bin"
#define MAX_DAYS 65590
#define MAX_MINUTES (MAX_DAYS * 390)
#define MAX_BUF (225723948 + 4)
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

void get_tradable_days(size_t *len)
{
    FILE *fp = fopen(TRADABLE_DAYS_FILE, "rb");
    if (fp == NULL)
    {
        puts("fp is null");
        exit(0);
    }
    fseek(fp, 0, SEEK_END);
    *len = ftell(fp);
    rewind(fp);
    if (*len != fread(tradable_days, 1, *len, fp))
        printf(TRADABLE_DAYS_FILE" did not read enough\n");
    fclose(fp);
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

int parse_open_close_and_ts(const size_t len, size_t *num_minutes)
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

        if ((size_t)(end - p) < 20u)
            break;

        parse_ts_fields(p, &ts[minute]);
        unix_from_file[minute] = to_unix(&ts[minute]);

        if (ts_wrong(previous_ts, ts + minute))
        {
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -1;
        }

        previous_ts = ts + minute;

        p += 19;
        // comma where it shouldnt be.
        if (*p != ',')
        {
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -2;
        }

        p++;
        open[minute] = strtof(p, &q);
        if (q == p)
        {
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -3;
        }

        p = q;
        // comma where it shouldnt be.
        if (p >= end || *p != ',')
            return -4;

        p++;
        // comma where it shouldnt be.
        if (p >= end)
            return -5;

        while (p < end && *p != ',')
            p++;
        // comma where it shouldnt be.
        if (p >= end)
            return -6;

        p++;
        // comma where it shouldnt be.
        while (p < end && *p != ',')
            p++;
        if (p >= end)
            return -7;

        p++;
        close[minute] = strtof(p, &q);
        
        // comma where it shouldnt be.
        if (q == p)
        {
            for (int i = -40; i < 20; ++i)
                printf("%c", *(p+i));
            return -8;
        }

        // price change too high
        if (minute > 0)
        {
            const float change = open[minute] / open[minute-1];
            if (change > MAX_PRICE_CHANGE || change < MIN_PRICE_CHANGE)
            {
                pts(&ts[minute], ' ');
                printf(" final: %f initial: %f\n", open[minute], open[minute-1]);
                return -9;
            }
        }

        // constrain to non-zero prices.
        if (open[minute] < MIN_PRICE)
            open[minute] = MIN_PRICE;

        // if (++k > 100)
        // {
        //     printf("%f\n", open[minute]);
        // }

        // price too low for too long.
        // if (open[minute] < MIN_PRICE)
        // {
        //     min_price_count++;
        //     if (min_price_count >= MIN_PRICE_COUNT)
        //         return -10;
        // }

        p = q;
        minute++;

        // gap between data too wide.
        // if (unix_from_file[minute] - unix_from_file[minute - 1] > MAX_MINUTE_GAP)
        //     return -9;

        while (p < end && *p != '\n')
            p++;
        if (p < end && *p == '\n')
            p++;
    }

    *num_minutes = minute;


    return 0;
}

void set_tradable_days(const size_t len)
{
    for (int i = 0, k = 0; i < len / sizeof(Day); ++i)
    {
        uint8_t minute = START_MINUTE;
        uint8_t hour = START_HOUR;
        const uint8_t current_day = tradable_days[i].day;
        const uint8_t current_month = tradable_days[i].month;
        const uint16_t current_year = tradable_days[i].year;
        for (uint16_t j = 0; j < 390; ++j)
        {
            filled.ts[k].year = current_year;
            filled.ts[k].month = current_month;
            filled.ts[k].day = current_day;
            filled.ts[k].hour = hour;
            filled.ts[k].minute = minute++;
            filled.unix_ts[k] = to_unix(&filled.ts[k]);
            k++;

            if (minute == 60)
            {
                minute = 0;
                hour++;
            }
        }
    }
}

static inline bool equal_ts(TS *a, TS *b)
{
    return a->year == b->year && a->month == b->month && a->day == b->day && a->hour == b->hour && a->minute == b->minute;
}

static inline bool within_tradable_time(TS *a)
{
    return a->hour < END_HOUR && ((a->hour * 60 + a->minute) > (START_HOUR * 60 + START_MINUTE));
}

void ffill(size_t *const num_minutes, size_t *const start_index)
{
    const size_t minutes_from_file = *num_minutes;
    const size_t filled_len = MAX_MINUTES;

    size_t i = 0;

    while (i < filled_len && filled.unix_ts[i] < unix_from_file[0])
        ++i;

    *start_index = i;

    if (i >= filled_len || minutes_from_file == 0)
    {
        *num_minutes = 0;
        return;
    }

    filled.open[i] = open[0];

    size_t j = 1;

    while (j < minutes_from_file)
    {
        while (j < minutes_from_file && !within_tradable_time(ts + j))
            ++j;

        if (j >= minutes_from_file)
            break;

        if (i >= filled_len)
            break;

        if (filled.unix_ts[i] == unix_from_file[j])
            filled.open[i++] = open[j++];
        else if (filled.unix_ts[i] > unix_from_file[j])
            while(filled.unix_ts[i] > unix_from_file[++j]);
        else
        {
            filled.open[i] = close[j - 1];

            while (true)
            {
                if ((i + 1) >= filled_len)
                {
                    i = filled_len;
                    break;
                }

                ++i;
                filled.open[i] = filled.open[i-1];

                if (filled.unix_ts[i] >= unix_from_file[j])
                    break;
            }
        }
    }

    if (i < *start_index)
    {
        *num_minutes = 0;
        return;
    }

    if (i > filled_len)
        i = filled_len;

    *num_minutes = i - *start_index;
}

void save(const char *const stock, const size_t start_index, const size_t num_minutes)
{
    char file[512];

    if (stock == NULL)
        return;

    if ((start_index + num_minutes) < start_index)
        return;

    if ((start_index + num_minutes) > MAX_MINUTES)
    {
        fprintf(stderr, "stock: %10.10s open start=%zu n=%zu len=%u\n",
                stock, start_index, num_minutes, MAX_MINUTES);
        return;
    }

    {
        const int n = snprintf(file, sizeof(file), "%s%s", OUTPUT_STOCKS_DIR, stock);
        if (n < 0 || (size_t)n >= sizeof(file))
        {
            fprintf(stderr, "Path too long for OUTPUT_STOCKS_DIR + stock\n");
            return;
        }

        FILE *fp = fopen(file, "wb");
        if (fp == NULL)
        {
            perror("fopen(open)");
            return;
        }

        const size_t wrote = fwrite(&filled.open[start_index], sizeof(filled.open[0]), num_minutes, fp);
        if (wrote != num_minutes)
            perror("fwrite(open)");

        fclose(fp);
    }

    {
        const int n = snprintf(file, sizeof(file), "%s%s", OUTPUT_STOCKS_TS_DIR, stock);
        if (n < 0 || (size_t)n >= sizeof(file))
        {
            fprintf(stderr, "Path too long for OUTPUT_STOCKS_TS_DIR + stock\n");
            return;
        }

        FILE *fp = fopen(file, "wb");
        if (fp == NULL)
        {
            puts(file);
            perror("fopen(unix_ts)");
            return;
        }

        const size_t wrote = fwrite(&filled.unix_ts[start_index], sizeof(filled.unix_ts[0]), num_minutes, fp);
        if (wrote != num_minutes)
            perror("fwrite(unix_ts)");

        fclose(fp);
    }
}

void process_stock(const char *const folder_name, const char const* stock, size_t num_minutes, size_t start_index, size_t file_len)
{
    static char file[64];
    memset(filled.open, 0, sizeof(filled.open));
    memset(open, 0, sizeof(open));
    memset(close, 0, sizeof(close));
    memset(ts, 0, sizeof(ts));
    memset(unix_from_file, 0, sizeof(unix_from_file));    
    // memset(buf, 0, sizeof(buf));

    sprintf(file, "%s%s", folder_name, stock);
    read_csv_to_buf(file, &file_len);

    int val = parse_open_close_and_ts(file_len, &num_minutes);
    if (val)
        printf("stock: %s exit code from parse_open_close_and_ts %d\n", stock, val);
    
    ffill(&num_minutes, &start_index);

    save(stock, start_index, num_minutes);  
}

int main()
{
    size_t num_tradable_days, num_minutes, file_len, start_index;
    get_tradable_days(&num_tradable_days);
    set_tradable_days(num_tradable_days);

    FILE *fp = fopen("tradable_unix", "wb");
    fwrite(filled.unix_ts, 1, sizeof(filled.unix_ts), fp);
    fclose(fp);

    DIR *dir;
    dir = opendir(STOCKS_DIR);
    struct dirent *ent;
    int i = 0, c = 0;
    while((ent = readdir(dir)) != NULL)
    {
        if (ent->d_name[0] == '.')
            continue; 

        ++c;
        if (++i > 10)
        {
            printf("%d %s     \r", c, ent->d_name);
            i = 0;
        }
        fflush(stdout);

        // if (strcmp("COST", ent->d_name))
        //     continue;
        process_stock(STOCKS_DIR, ent->d_name, num_minutes, start_index, file_len);

        // if (i > 50)
        //     break;
    }

    puts("Done.");
    return EXIT_SUCCESS;
}

