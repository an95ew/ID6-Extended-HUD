#define _POSIX_C_SOURCE 200809L
#include "hud_app.h"
#include "drive_frame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void hud_app_defaults(hud_settings *s)
{
    hud_settings_default(s);
    s->sport_bar = 1;
    s->always = 1;
    s->cameras = 1;
}

void hud_app_load(hud_settings *s, const char *dir)
{
    char path[256], buf[512];
    size_t n;
    FILE *f;
    hud_app_defaults(s);
    snprintf(path, sizeof path, "%s/settings.txt", dir);
    if (!(f = fopen(path, "r"))) return;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    hud_settings_parse(s, buf, n);
}

int hud_app_save(const hud_settings *s, const char *dir)
{
    char path[256], tmp[260], buf[512];
    int n = hud_settings_format(s, buf, sizeof buf), ok;
    FILE *f;
    if (n <= 0 || (size_t)n >= sizeof buf) return -1;
    snprintf(path, sizeof path, "%s/settings.txt", dir);
    snprintf(tmp, sizeof tmp, "%s.new", path);
    if (!(f = fopen(tmp, "w"))) return -1;
    ok = fwrite(buf, 1, (size_t)n, f) == (size_t)n;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

void hud_app_toggle(hud_settings *s, hud_app_item item)
{
    int *v;
    if (item == HUD_APP_ALWAYS && !s->sport_bar) return;   /* greyed out in the menu while Sport Bar is off */
    if (item == HUD_APP_CAM_ORANGE && !s->cameras) return;   /* and the colour while the camera warning is off */
    v = item == HUD_APP_SPORT_BAR ? &s->sport_bar : item == HUD_APP_ALWAYS ? &s->always
        : item == HUD_APP_CAMERAS ? &s->cameras : &s->cam_orange;
    *v = !*v;
}

const int hud_app_blink_rpm[HUD_APP_BLINK_CHOICES] = { 6200, 6300, 6400, 6500, 6600 };

void hud_app_set_blink(hud_settings *s, int i)
{
    if (i >= 0 && i < HUD_APP_BLINK_CHOICES) s->blink_rpm = hud_app_blink_rpm[i];
}

void hud_app_blink_label(const hud_settings *s, char *out, size_t cap)
{
    snprintf(out, cap, "Red lights from %d,%03d RPM", s->blink_rpm / 1000, s->blink_rpm % 1000);
}

const int hud_app_cam_dist_m[HUD_APP_CAM_DIST_CHOICES] = { 300, 500, 800 };

void hud_app_set_cam_dist(hud_settings *s, int i)
{
    if (i >= 0 && i < HUD_APP_CAM_DIST_CHOICES) s->cam_dist = hud_app_cam_dist_m[i];
}

void hud_app_cam_dist_label(const hud_settings *s, char *out, size_t cap)
{
    int ft = (s->cam_dist * 3281 / 1000 + 50) / 100 * 100;
    if (s->units) snprintf(out, cap, "Warning from %d,%03d ft before the camera", ft / 1000, ft % 1000);
    else snprintf(out, cap, "Warning from %d m before the camera", s->cam_dist);
}

void hud_app_set_value(hud_settings *s, int kind)
{
    if (s->sport_bar && kind >= 0 && kind < VALUE_KINDS) s->hud_value = kind;
}

void hud_app_value_label(const hud_settings *s, int not_available, char *out, size_t cap)
{
    static const char *const k_name[VALUE_KINDS] = { "", "Boost", "AFR", "Intake air", "Coolant", "Oil", "Trans temperature" };
    if (!s->hud_value) snprintf(out, cap, "Off. When on, revs up to 0.04 s later");
    else snprintf(out, cap, not_available ? "Not on this car: %s" : "On: %s, revs +0.04 s", k_name[s->hud_value]);
}

void hud_app_set_units(hud_settings *s, int units)
{
    if (units == 0 || units == 1) s->units = units;
}

void hud_app_units_label(const hud_settings *s, char *out, size_t cap)
{
    snprintf(out, cap, "Units: %s", s->units ? "Imperial (psi, F, ft)" : "Metric (bar, C, m)");
}

int hud_app_wants_worker(const hud_settings *s) { return s->sport_bar || s->cameras; }

const char *hud_app_conflict(const char *plugins_dir)
{
    /* the packaged HUD Gauges (connector 107); others get added here when we meet them */
    static const char *const k_others[] = { "HudTest" };
    char path[256];
    size_t i;
    for (i = 0; i < sizeof k_others / sizeof k_others[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", plugins_dir, k_others[i]);
        if (access(path, F_OK) == 0) return k_others[i];
    }
    return NULL;
}

int hud_app_worker_argv(const char *dir, const char *gateway, char *buf, size_t cap, const char **argv, int max)
{
    /* The colour M band with the camera warning (owner, 2026-12-23), level 1: two pictures under way at most, the shortest delay. in_flight comes from settings.txt.
       The split Sport Bar before it stays in the worker (--layout split ...: git log of this list). */
    static const char *const k_fixed[] = {
        "--draw-live", "--scene", "band", "--smooth", "1", "--most-inst", "2", "--udp-port", "42873", "--pipeline",
    };
    const char *paths[4];
    size_t used = 0, i;
    int argc = 0;
    char *p = buf;
    /* cameras.txt: the speed-camera list (tools/cameras_build.py); none = no camera alerts */
    const char *fmt[4] = { "%s/hud-sportbar-qnx", "%s/shift-deck-qnx", "%s/settings.txt", "%s/cameras.txt" };
    for (i = 0; i < 4; i++) {
        int n = snprintf(p, cap - used, fmt[i], dir);
        if (n < 0 || (size_t)n >= cap - used) return -1;
        paths[i] = p;
        p += n + 1;
        used += (size_t)n + 1;
    }
    if (max < (int)(sizeof k_fixed / sizeof k_fixed[0]) + 10) return -1;
    argv[argc++] = paths[0];
    for (i = 0; i < sizeof k_fixed / sizeof k_fixed[0]; i++) argv[argc++] = k_fixed[i];
    argv[argc++] = "--collector";
    argv[argc++] = paths[1];
    argv[argc++] = "--host";
    argv[argc++] = gateway;
    argv[argc++] = "--settings";
    argv[argc++] = paths[2];
    argv[argc++] = "--cameras";
    argv[argc++] = paths[3];
    argv[argc] = NULL;
    return argc;
}

void hud_app_version_label(char *out, size_t cap)
{
    snprintf(out, cap, "Version %s, released %s", HUD_APP_VERSION, HUD_APP_RELEASED);
}

/* "# key value" header value into out, trimmed; 1 when the line is that key */
static int header(const char *line, const char *key, char *out, size_t cap)
{
    size_t k = strlen(key), n;
    if (strncmp(line, "# ", 2) || strncmp(line + 2, key, k) || line[2 + k] != ' ') return 0;
    line += 3 + k;
    n = strcspn(line, "\r\n");
    while (n && line[n - 1] == ' ') n--;
    if (n >= cap) n = cap - 1;
    memcpy(out, line, n);
    out[n] = 0;
    return 1;
}

void hud_app_cameras_line(hud_cams_meta *m, const char *line)
{
    char *e;
    while (*line == ' ' || *line == '\t') line++;
    if (*line == '#') {
        char date[16];
        if (header(line, "date", date, sizeof date)) {
            if (strlen(date) == 10 && date[4] == '-' && date[7] == '-' && strspn(date, "0123456789-") == 10)
                memcpy(m->date, date, 11);
        }
        else if (header(line, "iso", date, sizeof date)) {
            if (strlen(date) == 2) memcpy(m->iso, date, 3);
        }
        else header(line, "country", m->country, sizeof m->country);
        return;
    }
    strtod(line, &e);
    if (e != line) m->count++;
}

void hud_app_cameras_label(const char *dir, char *out, size_t cap)
{
    char path[256], line[256];
    hud_cams_meta m;
    FILE *f;
    snprintf(path, sizeof path, "%s/cameras.txt", dir);
    if (!(f = fopen(path, "r"))) {
        snprintf(out, cap, "Speed cameras: no list installed");
        return;
    }
    memset(&m, 0, sizeof m);
    while (fgets(line, sizeof line, f)) hud_app_cameras_line(&m, line);
    fclose(f);
    snprintf(out, cap, "Speed cameras: %s-%d-%s", m.iso[0] ? m.iso : m.country[0] ? m.country : "?", m.count,
             m.date[0] ? m.date : "?");
}

void hud_app_status(const hud_settings *s, int running, const char *conflict, int restarts, char *out, size_t cap)
{
    if (conflict) snprintf(out, cap, "Off: remove %s first (two HUD apps freeze the HUD)", conflict);
    else if (!hud_app_wants_worker(s)) snprintf(out, cap, "Off");
    else if (!running) snprintf(out, cap, restarts ? "Stopped, retrying (%d)" : "Starting", restarts);
    else if (!s->sport_bar) snprintf(out, cap, "Running: camera warning only");
    else if (s->hud_value) snprintf(out, cap, "%s", s->always ? (s->cameras ? "Running: bar, value, camera warning" : "Running: bar and value")
                                                     : (s->cameras ? "Sport and Sport+: bar, value, camera" : "Sport and Sport+: bar, value"));
    else if (!s->always) snprintf(out, cap, s->cameras ? "Running: bar in Sport and Sport+, camera warning"
                                                       : "Running: bar in Sport and Sport+");
    else snprintf(out, cap, s->cameras ? "Running: bar and camera warning" : "Running: bar");
}
