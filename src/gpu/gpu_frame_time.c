/* GPU running time per flip; see gpu_frame_time.h. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef LONG NTSTATUS;
#include <d3dkmthk.h>

#include "gpu_frame_time.h"
#include "render_scale.h"
#include "platform/host_time.h"

#define MAX_ENGINES 64u
#define REPORT_NS 10000000000ull
#define DEFAULT_EVERY_MS 100u

typedef struct {
    uint64_t graphics;      /* this process, 3D engines; 100 ns units */
    uint64_t engines;       /* this process, every other engine */
    uint64_t everyone;      /* every process, 3D engines */
    int everyone_known;
    unsigned clock_mhz;
} Sample;

typedef struct {
    uint64_t start_ns, graphics, engines, programs, wait_ns, clock_mhz;
    unsigned flips, rows;
    int programs_unknown;
} Interval;

static FILE *s_file;
static int s_measuring;
static LUID s_adapter;
static HANDLE s_process;
static unsigned s_engines;
static uint8_t s_graphics[MAX_ENGINES];     /* engine i is a 3D engine */
static Sample s_last;
static uint64_t s_every_ns;     /* the least time between two rows */
static uint64_t s_row_ns, s_row_flips;      /* the last row's time and flip */
static uint64_t s_wait_ns, s_flips;
static float s_drawn_scale;     /* the scale changes only inside a flip */
static Interval s_report;

int gpu_frame_time_parse(void)
{
    const char *path = getenv("RECOMP_GPU_FRAME_TIME");
    const char *every = getenv("RECOMP_GPU_FRAME_TIME_MS");
    unsigned long ms = DEFAULT_EVERY_MS;

    if (!path || !*path || s_file)
        return 1;
    if (every && *every) {
        char *end;
        ms = strtoul(every, &end, 10);
        if (*every < '0' || *every > '9' || *end || ms > 1000) {
            fprintf(stderr, "[GPU-TIME] RECOMP_GPU_FRAME_TIME_MS must be a whole number from"
                            " 0 (every flip) to 1000, got '%s'\n", every);
            return 0;
        }
    }
    s_every_ns = ms * 1000000ull;
    s_file = fopen(path, "w");
    if (!s_file) {
        fprintf(stderr, "[GPU-TIME] cannot create the RECOMP_GPU_FRAME_TIME file %s\n", path);
        return 0;
    }
    fputs("flip,t_us,gpu_us,other_engines_us,other_programs_us,wait_us,clock_mhz,scale\n",
          s_file);
    fflush(s_file);
    return 1;
}

int gpu_frame_time_requested(void) { return s_file != NULL; }

static NTSTATUS query_engine(D3DKMT_QUERYSTATISTICS_TYPE type, unsigned engine,
                             D3DKMT_QUERYSTATISTICS *query)
{
    memset(query, 0, sizeof *query);
    query->Type = type;
    query->AdapterLuid = s_adapter;
    if (type == D3DKMT_QUERYSTATISTICS_PROCESS_NODE) {
        query->hProcess = s_process;
        query->QueryProcessNode.NodeId = engine;
    } else {
        query->QueryNode.NodeId = engine;
    }
    return D3DKMTQueryStatistics(query);
}

static NTSTATUS take_sample(Sample *now)
{
    D3DKMT_QUERYSTATISTICS query;
    NTSTATUS status;
    unsigned i;

    memset(now, 0, sizeof *now);
    now->everyone_known = 1;
    for (i = 0; i < s_engines; ++i) {
        uint64_t time;
        status = query_engine(D3DKMT_QUERYSTATISTICS_PROCESS_NODE, i, &query);
        if (status < 0)
            return status;
        time = (uint64_t)query.QueryResult.ProcessNodeInformation.RunningTime.QuadPart;
        if (!s_graphics[i]) {
            now->engines += time;
            continue;
        }
        now->graphics += time;
        if (query_engine(D3DKMT_QUERYSTATISTICS_NODE, i, &query) < 0) {
            now->everyone_known = 0;
            continue;
        }
        now->everyone += (uint64_t)
            query.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart;
        if (!now->clock_mhz)
            now->clock_mhz = (unsigned)
                (query.QueryResult.NodeInformation.NodePerfData.Frequency / 1000000u);
    }
    return 0;
}

/* Counts the adapter's engines and marks the 3D ones. */
static NTSTATUS find_engines(unsigned *graphics)
{
    D3DKMT_OPENADAPTERFROMLUID open;
    D3DKMT_CLOSEADAPTER close;
    D3DKMT_QUERYSTATISTICS query;
    NTSTATUS status;
    unsigned i;

    *graphics = 0;
    memset(&query, 0, sizeof query);
    query.Type = D3DKMT_QUERYSTATISTICS_ADAPTER;
    query.AdapterLuid = s_adapter;
    status = D3DKMTQueryStatistics(&query);
    if (status < 0)
        return status;
    s_engines = min(query.QueryResult.AdapterInformation.NodeCount, MAX_ENGINES);
    memset(&open, 0, sizeof open);
    open.AdapterLuid = s_adapter;
    status = D3DKMTOpenAdapterFromLuid(&open);
    if (status < 0)
        return status;
    for (i = 0; i < s_engines; ++i) {
        D3DKMT_NODEMETADATA node;
        D3DKMT_QUERYADAPTERINFO info;
        memset(&node, 0, sizeof node);
        node.NodeOrdinalAndAdapterIndex = i;
        memset(&info, 0, sizeof info);
        info.hAdapter = open.hAdapter;
        info.Type = KMTQAITYPE_NODEMETADATA;
        info.pPrivateDriverData = &node;
        info.PrivateDriverDataSize = sizeof node;
        s_graphics[i] = D3DKMTQueryAdapterInfo(&info) >= 0 &&
                        node.NodeData.EngineType == DXGK_ENGINE_TYPE_3D;
        *graphics += s_graphics[i];
    }
    close.hAdapter = open.hAdapter;
    D3DKMTCloseAdapter(&close);
    return 0;
}

static void unavailable(const char *what, NTSTATUS status)
{
    fprintf(stderr, "[GPU-TIME] GPU time is unavailable: %s (status 0x%08lX);"
                    " no more rows are written\n", what, (unsigned long)status);
    gpu_frame_time_close();
}

void gpu_frame_time_open(uint32_t luid_low, int32_t luid_high)
{
    unsigned graphics;
    NTSTATUS status;

    if (!s_file || s_measuring)
        return;
    s_adapter.LowPart = luid_low;
    s_adapter.HighPart = luid_high;
    /* The statistics call rejects the pseudo-handle of GetCurrentProcess(). */
    s_process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, GetCurrentProcessId());
    if (!s_process) {
        unavailable("cannot open this process", (NTSTATUS)GetLastError());
        return;
    }
    status = find_engines(&graphics);
    if (status < 0 || !graphics) {
        unavailable("the adapter reports no graphics engine", status);
        return;
    }
    status = take_sample(&s_last);
    if (status < 0) {
        unavailable("cannot read the running time", status);
        return;
    }
    s_wait_ns = s_flips = s_row_flips = 0;
    s_drawn_scale = 0.0f;
    memset(&s_report, 0, sizeof s_report);
    s_row_ns = s_report.start_ns = xbox_HostNowNs();
    s_measuring = 1;
    fprintf(stderr, "[GPU-TIME] measuring GPU time per flip on %u engines (%u graphics),"
                    " at most one row per %u ms, into %s\n", s_engines, graphics,
            (unsigned)(s_every_ns / 1000000u), getenv("RECOMP_GPU_FRAME_TIME"));
}

uint64_t gpu_frame_time_wait_begin(void)
{
    return s_measuring ? xbox_HostNowNs() : 0;
}

void gpu_frame_time_wait_finish(uint64_t begin)
{
    if (s_measuring && begin)
        s_wait_ns += xbox_HostNowNs() - begin;
}

void gpu_frame_time_flip(void)
{
    uint64_t graphics, engines, everyone, programs, now, elapsed;
    float next_scale = gpu_scale_value();
    char shared[32] = "";
    Sample taken;
    NTSTATUS status;

    if (!s_measuring)
        return;
    ++s_flips;
    if (s_drawn_scale == 0.0f)
        s_drawn_scale = next_scale;
    /* Reading the counters takes about a millisecond, on the thread that limits
     * the frame rate. A new render size starts a new row. */
    if (xbox_HostNowNs() - s_row_ns < s_every_ns && next_scale == s_drawn_scale)
        return;
    status = take_sample(&taken);
    if (status < 0) {
        unavailable("cannot read the running time", status);
        return;
    }
    now = xbox_HostNowNs();
    graphics = taken.graphics - s_last.graphics;
    engines = taken.engines - s_last.engines;
    /* Read a moment apart, so this process's share can be the larger. */
    programs = 0;
    if (taken.everyone_known && s_last.everyone_known) {
        everyone = taken.everyone - s_last.everyone;
        programs = everyone > graphics ? everyone - graphics : 0;
        snprintf(shared, sizeof shared, "%.1f", (double)programs / 10.0);
    } else {
        s_report.programs_unknown = 1;
    }
    fprintf(s_file, "%llu,%llu,%.1f,%.1f,%s,%.1f,%u,%.4f\n", (unsigned long long)s_flips,
            (unsigned long long)(now / 1000u), (double)graphics / 10.0, (double)engines / 10.0,
            shared, (double)s_wait_ns / 1000.0, taken.clock_mhz, s_drawn_scale);
    fflush(s_file);
    s_drawn_scale = next_scale;
    s_report.flips += (unsigned)(s_flips - s_row_flips);
    s_report.rows++;
    s_report.graphics += graphics;
    s_report.engines += engines;
    s_report.programs += programs;
    s_report.wait_ns += s_wait_ns;
    s_report.clock_mhz += taken.clock_mhz;
    s_last = taken;
    s_row_ns = now;
    s_row_flips = s_flips;
    s_wait_ns = 0;
    elapsed = now - s_report.start_ns;
    if (elapsed >= REPORT_NS) {
        snprintf(shared, sizeof shared, s_report.programs_unknown ? "unknown" : "%.0f%% busy",
                 (double)s_report.programs * 1e4 / (double)elapsed);
        fprintf(stderr, "[GPU-TIME] %u flips in %.0f ms: graphics %.3f ms/flip"
                        " (%.0f%% busy), other engines %.3f ms/flip,"
                        " other programs %s, waited %.3f ms/flip,"
                        " mean clock %llu MHz\n",
                s_report.flips, (double)elapsed / 1e6,
                (double)s_report.graphics / 1e4 / s_report.flips,
                (double)s_report.graphics * 1e4 / (double)elapsed,
                (double)s_report.engines / 1e4 / s_report.flips,
                shared,
                (double)s_report.wait_ns / 1e6 / s_report.flips,
                (unsigned long long)(s_report.clock_mhz / s_report.rows));
        memset(&s_report, 0, sizeof s_report);
        s_report.start_ns = now;
    }
}

void gpu_frame_time_close(void)
{
    if (s_file)
        fclose(s_file);
    if (s_process)
        CloseHandle(s_process);
    s_file = NULL;
    s_process = NULL;
    s_measuring = 0;
}
