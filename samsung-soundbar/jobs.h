/* The commands of samsung-soundbar. Part of samsung_soundbar.c, after bar.h.
 *
 * Each command becomes a job of its soundbar, one at a time. A job is done when the soundbar confirmed
 * the new value, or when the value read back is the new one. */

typedef struct { const char *cmd; int kind, fn; const char *wam; const char *what; int delta; } act_t;
static const act_t s_acts[] = {
    /* the sound of the TV over eARC or ARC: soundbars with WAM call that input "optical" */
    {"InputTV", K_SET, F_INPUT, "optical|arc", "the TV input", 0},
    {"InputHDMI1", K_SET, F_INPUT, "hdmi1", "HDMI 1", 0}, {"InputHDMI2", K_SET, F_INPUT, "hdmi2", "HDMI 2", 0},
    {"InputBluetooth", K_SET, F_INPUT, "bt", "Bluetooth", 0}, {"InputOptical", K_SET, F_INPUT, "optical", "the optical input", 0},
    {"InputWiFi", K_SET, F_INPUT, "wifi", "Wi-Fi", 0}, {"InputAux", K_SET, F_INPUT, "aux", "AUX", 0},
    {"InputCoaxial", K_SET, F_INPUT, "coaxial", "the coaxial input", 0}, {"InputUSB", K_SET, F_INPUT, "usb", "USB", 0},
    {"InputTVSpeakers", K_TVSPEAKERS, F_INPUT, "avsource", "the TV speakers", 0},
    {"SoundStandard", K_SET, F_SOUND, "standard", "", 0}, {"SoundSurround", K_SET, F_SOUND, "surround", "", 0},
    {"SoundGame", K_SET, F_SOUND, "game", "", 0}, {"SoundAdaptive", K_SET, F_SOUND, "adaptive sound", "", 0},
    {"SoundMovie", K_SET, F_SOUND, "movie", "", 0}, {"SoundMusic", K_SET, F_SOUND, "music", "", 0},
    {"SoundClearVoice", K_SET, F_SOUND, "clear voice", "", 0}, {"SoundDTSVirtualX", K_SET, F_SOUND, "dts virtual:x", "", 0},
    {"PowerOn", K_POWER, F_POWER, "1", "", 0}, {"PowerOff", K_POWER, F_POWER, "0", "", 0}, {"PowerToggle", K_POWER, F_POWER, "", "", 0},
    {"MuteOn", K_SET, F_MUTE, "on", "to mute", 0}, {"MuteOff", K_SET, F_MUTE, "off", "to unmute", 0},
    {"MuteToggle", K_MUTE, F_MUTE, "", "", 0}, {"VolumeMute", K_MUTE, F_MUTE, "", "", 0}, {"Mute", K_MUTE, F_MUTE, "", "", 0},
    {"EQNone", K_EQ, F_EQ, "NONE", "", 0}, {"EQPop", K_EQ, F_EQ, "POP", "", 0}, {"EQJazz", K_EQ, F_EQ, "JAZZ", "", 0},
    {"EQClassic", K_EQ, F_EQ, "CLASSIC", "", 0}, {"EQCustom", K_EQ, F_EQ, "CUSTOM", "", 0},
    {"WooferUp", K_STEP, F_WOOFER, "", "woofer", 1}, {"WooferDown", K_STEP, F_WOOFER, "", "woofer", -1},
    {"BassUp", K_STEP, F_BASS, "", "bass", 1}, {"BassDown", K_STEP, F_BASS, "", "bass", -1},
    {"TrebleUp", K_STEP, F_TREBLE, "", "treble", 1}, {"TrebleDown", K_STEP, F_TREBLE, "", "treble", -1},
    {"RearUp", K_STEP, F_REAR, "", "rear level", 1}, {"RearDown", K_STEP, F_REAR, "", "rear level", -1},
    {"VoiceFeedbackOn", K_SET, F_VOICE, "on", "voice feedback", 0}, {"VoiceFeedbackOff", K_SET, F_VOICE, "off", "voice feedback", 0},
    {NULL, 0, 0, NULL, NULL, 0}
};

/* Never sent, whatever the user writes: resets, network, region, update server and service mode, a
 * method that can hang the soundbar, and two that give away or disturb its Wi-Fi */
static const char s_never[] = "FactoryReset|SetAp|SetApManual|SetIpInfo|SetBuyer|SetSwuServerType|SetSwuTestServer|SetManualSpeakerUpgrade|"
    "SetDebugMode|SetUartOnOff|SetBtDut|SetShopMode|SetUrlPlayback|GetApPasswordInfo|GetApList";

static int s_sock = -1; /* the plugin's socket: replies go out of it */

static void reply(const char *id, int ok, const char *why) {
    plg_msg_t m;
    if (!id[0]) return;
    memset(&m, 0, sizeof(m));
    snprintf(m.id, sizeof(m.id), "%s", id);
    plg_reply(s_sock, &m, ok, ok ? "" : why);
}

/* ---- Inputs and their names ---- */

/* The letters and digits of a name without "Input" before it, for a user's own names ("HDMI 1") */
static void input_word(const char *name, char *out, size_t sz) {
    size_t n = 0;
    if (plg_prefix(name, "Input")) name += 5;
    for (; *name && n + 1 < sz; name++) if (isalnum((unsigned char)*name)) out[n++] = *name;
    out[n] = '\0';
}

/* The input command that a command or a name on the Hub means, NULL: none */
static const act_t *input_act(const char *cmd) {
    static const char *const alias[][2] = {{"ARC", "TV"}, {"eARC", "TV"}, {"TVARC", "TV"}, {"DIN", "Optical"}, {"BT", "Bluetooth"}, {"HDMI", "HDMI1"}};
    char want[24], have[24];
    input_word(cmd, want, sizeof(want));
    for (size_t i = 0; i < sizeof(alias) / sizeof(alias[0]); i++) if (plg_streq(alias[i][0], want)) snprintf(want, sizeof(want), "%s", alias[i][1]);
    for (const act_t *a = s_acts; a->cmd; a++) {
        if (a->fn != F_INPUT) continue;
        input_word(a->cmd, have, sizeof(have));
        if (plg_streq(want, have)) return a;
    }
    return NULL;
}

/* For the Hub's list of inputs (hub_devices.h) */
static int input_command(const char *cmd) {
    return plg_prefix(cmd, "input:") || (plg_prefix(cmd, "Input") && input_act(cmd));
}

/* The input the soundbar is on is the one this command selects */
static int input_is(const bar_t *b, const char *cmd) {
    const char *now = b->cur[F_INPUT];
    const act_t *a = input_act(cmd);
    int tv_speakers = b->cur[F_SPEAKER][0] && !plg_streq(b->cur[F_SPEAKER], "normal");
    if (a && a->kind == K_TVSPEAKERS) return tv_speakers;
    if (tv_speakers || !now[0]) return 0;
    if (plg_prefix(cmd, "input:")) return plg_streq(cmd + 6, now);
    if (!a) return 0;
    if (strcmp(a->cmd, "InputTV") == 0) return b->tv_in[0] ? plg_streq(now, b->tv_in) || plg_streq(now, "earc") : in_list("arc|earc|optical", now);
    return in_list(a->wam, now);
}

/* ---- Jobs ---- */

static void job_drop(bar_t *b) {
    if (!b->njobs) return;
    b->njobs--;
    memmove(&b->jobs[0], &b->jobs[1], (size_t)b->njobs * sizeof(b->jobs[0]));
}

static void job_end(bar_t *b, int ok, const char *why) {
    job_t *j = &b->jobs[0];
    if (!ok) printf("[-] " ID ": %s: %s\n", bar_name(b), why);
    reply(j->id, ok, why);
    if (j->fn >= 0 && BIT(j->fn) & READ_STATE) {
        s_dirty = 1; /* a step that waits for the state needs a report after its command */
        if (!b->wam) b->read_at = plg_mono_ms() + READ_SOON_MS;
    }
    if (j->kind == K_VOLUME) {
        b->vol_want = -1;
        b->vol_delta = 0;
    }
    job_drop(b);
}

static job_t *job_add(bar_t *b, const char *id, int kind, int fn, const char *val, const char *what) {
    if (b->njobs == (int)(sizeof(b->jobs) / sizeof(b->jobs[0]))) {
        reply(id, 0, "Too many commands at once");
        return NULL;
    }
    job_t *j = &b->jobs[b->njobs++];
    memset(j, 0, sizeof(*j));
    snprintf(j->id, sizeof(j->id), "%s", id);
    snprintf(j->val, sizeof(j->val), "%s", val);
    snprintf(j->what, sizeof(j->what), "%s", what);
    j->kind = kind;
    j->fn = fn;
    return j;
}

/* Why there is no way for this function */
static const char *no_way(const bar_t *b, int fn) {
    if (b->away || (!b->wam && !b->upnp.port)) return "The soundbar does not answer";
    if (!b->wam) return "Only volume and mute work over the network on this soundbar";
    if (fn == F_SOUND) return "This soundbar changes its sound mode only by infrared";
    return "This soundbar does not have this function";
}

/* Another way may do it: from the beginning with the next one */
static void job_next_way(bar_t *b, const char *why) {
    job_t *j = &b->jobs[0];
    j->way++;
    j->phase = j->alt = 0;
    if (way_of(b, j->fn, 1, j->way) < 0) job_end(b, 0, why);
}

/* The value of the job was refused, or did nothing */
static void job_value_no(bar_t *b, const char *value) {
    job_t *j = &b->jobs[0];
    char why[100];
    if (j->fn == F_INPUT) {
        size_t n = strlen(b->no);
        /* stored when it said so, when its own list has no such input, else when it did nothing twice. Never
         * when its list has it, or when it was just switched on. */
        int maybe = just_on(b) || in_list(b->has, value);
        int certain = !maybe && ((b->sure && strcmp(b->cur[F_POWER], "1") == 0) || in_list(b->hasnt, value));
        if (!certain && !maybe) {
            certain = strcmp(b->missed_in, value) == 0;
            snprintf(b->missed_in, sizeof(b->missed_in), "%s", certain ? "" : value);
        }
        if (!certain) j->unsure = 1;
        if (certain && !in_list(b->no, value) && n + strlen(value) + 2 < sizeof(b->no) && strcmp(b->cur[F_POWER], "0") != 0) {
            snprintf(b->no + n, sizeof(b->no) - n, "%s%s", n ? "|" : "", value);
            caps_save(b);
        }
        j->alt++; /* the next value, from the start */
        j->phase = 0;
        return;
    }
    snprintf(why, sizeof(why), "The soundbar refused %s", j->what[0] ? j->what : j->val);
    job_next_way(b, j->fn == F_SOUND ? no_way(b, F_SOUND) : why);
}

/* K_SET: sets the value, and reads it back when the answer does not show it */
static int run_set(bar_t *b, job_t *j) {
    char v[48];
    int w = way_of(b, j->fn, 1, j->way);
    if (w < 0) {
        job_end(b, 0, no_way(b, j->fn));
        return 1;
    }
    if (j->phase) return ask(b, FOR_JOB, w, j->fn, NULL);
    while (list_item(j->val, j->alt, v, sizeof(v))) {
        if (j->fn != F_INPUT || !in_list(b->no, v)) return ask(b, FOR_JOB, w, j->fn, v);
        j->alt++;
    }
    job_end(b, 0, j->unsure ? "The soundbar did not switch the input" : "This soundbar does not have this input");
    return 1;
}

static void set_answer(bar_t *b, job_t *j, int r) {
    char v[48];
    int tv = j->fn == F_INPUT && strcmp(j->what, "the TV input") == 0;
    if (!list_item(j->val, j->alt, v, sizeof(v))) v[0] = '\0';
    if (r == A_GONE) {
        job_next_way(b, "The soundbar does not answer");
        return;
    }
    if (!j->phase && r == A_NONE) {
        caps_set(b, b->way, j->fn, CAN_NOT);
        j->way--; /* the ways moved up by one */
        job_next_way(b, no_way(b, j->fn));
        return;
    }
    if (!j->phase && r == A_REFUSED) {
        job_value_no(b, v);
        return;
    }
    if (r == A_OK && (value_is(b, j->fn, v) || (tv && in_list("arc|optical|earc", b->cur[F_INPUT])))) {
        caps_set(b, b->way, j->fn, CAN_SET);
        if (tv && strcmp(b->tv_in, b->cur[F_INPUT]) != 0) {
            snprintf(b->tv_in, sizeof(b->tv_in), "%.15s", b->cur[F_INPUT]);
            caps_save(b);
        }
        if (b->missed_fn == j->fn + 1) b->missed_fn = 0;
        if (j->fn == F_INPUT) b->missed_in[0] = '\0';
        job_end(b, 1, "");
        return;
    }
    if (!j->phase) { /* no confirmation: look what it is now */
        j->phase = 1;
        return;
    }
    if (r != A_OK) {
        job_next_way(b, "The soundbar did not confirm the command");
        return;
    }
    /* it did nothing. Twice with different values: the function can only be read. */
    if (b->way == W_WAM && j->fn != F_INPUT) {
        if (just_on(b)) b->missed_fn = 0;
        else if (b->missed_fn == j->fn + 1 && !plg_streq(b->missed, v)) {
            b->can[W_WAM][j->fn] = 0; /* reading it worked, but that is no way to set it */
            caps_set(b, W_WAM, j->fn, CAN_NOT);
            j->way--;
        }
        if (!just_on(b)) b->missed_fn = j->fn + 1;
        snprintf(b->missed, sizeof(b->missed), "%.31s", v);
    }
    job_value_no(b, v);
}

/* K_STEP: a level one up or down. Its limits are not known: when it does not change, it is there. */
static int run_step(bar_t *b, job_t *j) {
    char v[16];
    int w = way_of(b, j->fn, 1, 0);
    if (w < 0) {
        job_end(b, 0, no_way(b, j->fn));
        return 1;
    }
    if (!j->phase) return ask(b, FOR_JOB, w, j->fn, NULL);
    snprintf(v, sizeof(v), "%d", j->sent);
    return ask(b, FOR_JOB, w, j->fn, v);
}

static void step_answer(bar_t *b, job_t *j, int r) {
    if (r == A_GONE) {
        job_end(b, 0, "The soundbar does not answer");
    } else if (j->phase) {
        if (r == A_OK) caps_set(b, b->way, j->fn, CAN_SET);
        job_end(b, r != A_REFUSED && r != A_NONE, "The soundbar refused it");
    } else if (r != A_OK) {
        if ((r == A_REFUSED && b->sure) || (b->silent & BIT(j->fn) && !just_on(b))) caps_set(b, b->way, j->fn, CAN_NOT);
        if (!just_on(b)) b->silent |= BIT(j->fn);
        job_end(b, 0, b->can[b->way][j->fn] & CAN_READ ? "The soundbar does not answer now" : "This soundbar does not have this function");
    } else if (j->fn == F_REAR && b->rear_off) {
        job_end(b, 0, "The rear speakers are not connected");
    } else {
        j->sent = atoi(b->cur[j->fn]) + j->delta;
        j->phase = 1;
    }
}

/* K_VOLUME: to b->vol_want, which moves on while a button is held. The steps add up when the soundbar is
 * slower than the button. */
static int run_volume(bar_t *b, job_t *j) {
    char v[16];
    int w = way_of(b, F_VOLUME, 1, j->way);
    if (w < 0) {
        job_end(b, 0, no_way(b, F_VOLUME));
        return 1;
    }
    if (b->vol_want < 0 || j->phase == 2) return ask(b, FOR_JOB, w, F_VOLUME, NULL);
    j->sent = b->vol_want;
    j->phase = 1;
    snprintf(v, sizeof(v), "%d", j->sent);
    return ask(b, FOR_JOB, w, F_VOLUME, v);
}

/* One step from "from": never past the user's limit, and not down to it when it is already higher */
static int volume_step(const bar_t *b, int from, int delta) {
    int to = from + delta, top = from > b->max_volume ? from : b->max_volume;
    return to < 0 ? 0 : to > top ? top : to;
}

static void volume_answer(bar_t *b, job_t *j, int r) {
    int now = atoi(b->cur[F_VOLUME]);
    if (r == A_GONE || (r != A_OK && j->phase != 1)) {
        job_next_way(b, "The soundbar does not answer");
    } else if (!j->phase) {
        b->vol_want = volume_step(b, now, b->vol_delta);
        b->vol_delta = 0;
    } else if (j->phase == 1 && (r == A_SILENT || r == A_UNSURE)) {
        j->phase = 2;
    } else if (r == A_REFUSED || now != j->sent) {
        job_next_way(b, "The soundbar refused the volume");
    } else if (b->vol_want != j->sent) {
        j->phase = 1; /* the button moved on */
    } else {
        caps_set(b, b->way, F_VOLUME, CAN_SET);
        job_end(b, 1, "");
    }
}

static void volume_command(bar_t *b, const plg_msg_t *m, int delta) {
    job_t *run = NULL;
    for (int i = 0; i < b->njobs; i++) if (b->jobs[i].kind == K_VOLUME) run = &b->jobs[i];
    int from = b->vol_want >= 0 ? b->vol_want : b->ev.stage == WAM_OPEN && b->cur[F_VOLUME][0] ? atoi(b->cur[F_VOLUME]) : -1;
    if (!delta) b->vol_want = (int)m->value > b->max_volume ? b->max_volume : (int)m->value;
    else if (from >= 0 && !b->away) b->vol_want = volume_step(b, from, delta);
    else b->vol_delta += delta; /* what it is now has to be read first */
    if (run && run->id[0] && plg_once(m)) {
        reply(m->id, 1, ""); /* the running job takes it along */
    } else if (run) {
        if (plg_once(m)) snprintf(run->id, sizeof(run->id), "%s", m->id);
    } else {
        if (!job_add(b, plg_once(m) ? m->id : "", K_VOLUME, F_VOLUME, "", "")) b->vol_want = -1, b->vol_delta = 0;
    }
}

/* K_MUTE: the other way round */
static void mute_answer(bar_t *b, job_t *j, int r) {
    if (r != A_OK) {
        job_next_way(b, r == A_GONE ? "The soundbar does not answer" : no_way(b, F_MUTE));
        return;
    }
    snprintf(j->val, sizeof(j->val), "%s", plg_streq(b->cur[F_MUTE], "on") ? "off" : "on");
    j->kind = K_SET;
}

/* ---- Power ---- */

#define WAKE_AGAIN_MS 5000
#ifndef WAKE_FOR_MS
#define WAKE_FOR_MS 45000
#endif

/* Wake-on-LAN, now and then again until the soundbar answers. The reply goes out with the first packet. */
static void job_wake(bar_t *b) {
    if (bar_wake(b) != 0) {
        job_end(b, 0, "The soundbar does not answer and its MAC address is not known: enter it, or turn the soundbar on once while the plugin runs");
        return;
    }
    b->wake_until = plg_mono_ms() + WAKE_FOR_MS;
    b->wake_next = plg_mono_ms() + WAKE_AGAIN_MS;
    job_end(b, 1, "");
}

/* K_POWER: what is it now? */
static int run_power(bar_t *b, job_t *j) {
    int w = way_of(b, F_POWER, 1, 0);
    if (w >= 0) return ask(b, FOR_JOB, w, F_POWER, NULL);
    if (b->upnp.port && !b->away) job_end(b, 0, no_way(b, F_POWER));
    else if (strcmp(j->val, "0") != 0) job_wake(b);
    else job_end(b, b->seen, no_way(b, F_POWER));
    return 1;
}

static void power_answer(bar_t *b, job_t *j, int r) {
    if (r == A_OK) {
        int on = strcmp(b->cur[F_POWER], "1") == 0;
        if (j->val[0] && (j->val[0] == '1') == on) {
            job_end(b, 1, "");
            return;
        }
        snprintf(j->val, sizeof(j->val), "%d", !on);
        snprintf(j->what, sizeof(j->what), "%s", on ? "to switch off" : "to switch on");
        j->kind = K_SET;
    } else if (r == A_GONE) {
        if (strcmp(j->val, "0") != 0) job_wake(b);
        else job_end(b, b->seen, "The soundbar does not answer"); /* off already */
    } else {
        job_end(b, 0, "The soundbar does not say whether it is on");
    }
}

/* A soundbar that is being woken: another packet, and is it there? */
static int wake_step(bar_t *b, uint64_t now) {
    if (now >= b->wake_until) {
        b->wake_until = 0;
        printf("[-] " ID ": %s did not wake up within %d s\n", bar_name(b), WAKE_FOR_MS / 1000);
        return 0;
    }
    if (now < b->wake_next) return 0;
    b->wake_next = now + WAKE_AGAIN_MS;
    bar_wake(b);
    int w = way_of(b, F_POWER, 1, 0);
    return w >= 0 ? ask(b, FOR_WAKE, w, F_POWER, NULL) : (b->detect = 1);
}

static void wake_answer(bar_t *b, int r) {
    if (r == A_GONE || r == A_SILENT || !b->wake_until) return;
    b->wake_until = 0;
    if (strcmp(b->cur[F_POWER], "0") == 0) job_add(b, "", K_SET, F_POWER, "1", "to switch on");
}

/* ---- Presets, and methods of the user's own ---- */

/* K_EQ: the number of the preset, from the soundbar's own list */
static int run_eq(bar_t *b, job_t *j) {
    char one[40];
    if (way_of(b, F_EQ, 1, 0) != W_WAM) {
        job_end(b, 0, no_way(b, F_EQ));
        return 1;
    }
    if (!b->eqs[0]) return ask(b, FOR_JOB, W_WAM, F_EQLIST, NULL);
    for (int i = 0; list_item(b->eqs, i, one, sizeof(one)); i++) {
        char *name = strchr(one, '=');
        if (!name || !plg_streq(name + 1, j->val)) continue;
        *name = '\0';
        snprintf(j->what, sizeof(j->what), "the preset %.24s", name + 1);
        snprintf(j->val, sizeof(j->val), "%s", one);
        j->kind = K_SET;
        return 1;
    }
    char why[200];
    snprintf(why, sizeof(why), "The soundbar has no such preset, only: %s", b->eqs);
    job_end(b, 0, why);
    return 1;
}

static int run_raw(bar_t *b, job_t *j) {
    if (!b->wam || b->away) {
        job_end(b, 0, b->wam ? "The soundbar does not answer" : no_way(b, F_EQ));
        return 1;
    }
    if (bar_ip(b) == 1) return 0;
    b->asking = FOR_JOB;
    b->way = W_WAM;
    b->fn = -1;
    b->set = 1;
    b->closed = 0;
    if (bar_ip(b) != 0 || wam_open(&b->cmd, b->ip, b->wam, j->ep, j->raw, "") != 0) answered(b, A_GONE);
    return 1;
}

static void raw_answer(bar_t *b, job_t *j, int r) {
    if (r == A_GONE) job_end(b, 0, "The soundbar does not answer");
    else if (r == A_REFUSED) job_end(b, 0, "The soundbar refused it");
    else if (r == A_SILENT) job_end(b, 0, "The soundbar did not answer: it may not have this function");
    else {
        if (plg_streq(j->ep, "CPM") && plg_streq(b->cur[F_INPUT], "wifi")) b->want |= BIT(F_PLAY);
        job_end(b, 1, "");
    }
}

static int word_ok(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)s[i]) && s[i] != '_') return 0;
    return n > 0 && n < 48;
}

/* "<Method> <type>:<name>=<value> ..." as XML. A value may have spaces: it ends before the next
 * <type>:<name>=. NULL, or why not. */
static const char *raw_xml(const char *s, char *out, size_t sz) {
    static const char *const wrong = "This command has a wrong value";
    char method[48], value[120], esc[240];
    size_t n = strcspn(s, " ");
    if (!word_ok(s, n)) return wrong;
    snprintf(method, sizeof(method), "%.*s", (int)n, s);
    if (in_list(s_never, method)) return "The plugin never sends this method: it could damage the soundbar's setup";
    size_t o = (size_t)snprintf(out, sz, "<name>%s</name>", method);
    for (s += n; *s;) {
        while (*s == ' ') s++;
        if (!*s) break;
        size_t t = strcspn(s, ":"), k = s[t] ? strcspn(s + t + 1, "=") : 0;
        int type = plg_prefix(s, "dec:") ? 1 : plg_prefix(s, "str:") ? 2 : plg_prefix(s, "cdata:") ? 3 : 0;
        if (!type || !word_ok(s + t + 1, k) || s[t + 1 + k] != '=') return wrong;
        const char *name = s + t + 1, *v = name + k + 1, *end = v + strlen(v);
        for (const char *p = strchr(v, ' '); p; p = strchr(p + 1, ' ')) {
            if (!plg_prefix(p + 1, "dec:") && !plg_prefix(p + 1, "str:") && !plg_prefix(p + 1, "cdata:")) continue;
            const char *w = strchr(p, ':') + 1;
            if (!word_ok(w, strcspn(w, "=")) || !w[strcspn(w, "=")]) continue;
            end = p;
            break;
        }
        if ((size_t)(end - v) >= sizeof(value)) return wrong;
        snprintf(value, sizeof(value), "%.*s", (int)(end - v), v);
        if (wam_xml_value(value, esc, sizeof(esc)) != 0 || (type == 3 && strstr(value, "]]>"))) return wrong;
        int len = type == 3 ? snprintf(out + o, sz - o, "<p type=\"cdata\" name=\"%.*s\" val=\"empty\"><![CDATA[%s]]></p>", (int)k, name, value)
                            : snprintf(out + o, sz - o, "<p type=\"%s\" name=\"%.*s\" val=\"%s\"/>", type == 1 ? "dec" : "str", (int)k, name, esc);
        if (len < 0 || o + (size_t)len >= sz) return wrong;
        o += (size_t)len;
        s = end;
    }
    return NULL;
}

/* K_TVSPEAKERS takes about 7 s. The reply goes out with the command, and its connection moves to
 * b->slow, so that the next command does not wait. */
static void tvspeakers_sent(bar_t *b) {
    wam_close(&b->slow);
    b->slow = b->cmd;
    b->slow.deadline = plg_mono_ms() + 15000;
    b->cmd.fd = -1;
    b->cmd.stage = WAM_IDLE;
    b->cmd.events = 0;
    b->cmd.deadline = UINT64_MAX;
    b->asking = 0;
    job_end(b, 1, "");
}

/* ---- Running them ---- */

/* The first job goes on. 0: it waits for a connection that another soundbar uses. */
static int job_run(bar_t *b) {
    job_t *j = &b->jobs[0];
    switch (j->kind) {
    case K_SET: return run_set(b, j);
    case K_STEP: return run_step(b, j);
    case K_VOLUME: return run_volume(b, j);
    case K_POWER: return run_power(b, j);
    case K_EQ: return run_eq(b, j);
    case K_RAW: return run_raw(b, j);
    default: break;
    }
    int w = way_of(b, j->fn, j->kind == K_TVSPEAKERS, j->way);
    if (j->kind == K_TVSPEAKERS && w != W_WAM) w = -1; /* no other API has it */
    if (w < 0) {
        job_end(b, 0, no_way(b, j->fn));
        return 1;
    }
    return ask(b, FOR_JOB, w, j->fn, j->kind == K_TVSPEAKERS ? "avsource" : NULL);
}

static void job_answer(bar_t *b, int r) {
    job_t *j = &b->jobs[0];
    if (!b->njobs) return;
    if (r == A_GONE) bar_missed(b, b->closed);
    switch (j->kind) {
    case K_SET: set_answer(b, j, r); break;
    case K_STEP: step_answer(b, j, r); break;
    case K_VOLUME: volume_answer(b, j, r); break;
    case K_MUTE: mute_answer(b, j, r); break;
    case K_POWER: power_answer(b, j, r); break;
    case K_RAW: raw_answer(b, j, r); break;
    case K_EQ:
        if (r == A_OK && b->eqs[0]) return;
        job_end(b, 0, r == A_GONE ? "The soundbar does not answer" : "This soundbar has no presets");
        break;
    default: job_end(b, 0, "The soundbar does not answer"); break;
    }
}

/* A command of the Hub. buf: the datagram, for the device's settings */
static void command(bar_t *b, const plg_msg_t *m, const char *buf) {
    const char *cmd = m->command;
    int up = plg_streq(cmd, "VolumeUp"), down = plg_streq(cmd, "VolumeDown");
    b->max_volume = (int)plg_json_num(buf, "max_volume", 100, 1, 100);
    plg_json_str(buf, "mac", b->mac, sizeof(b->mac));
    if (up || down) {
        int step = (int)plg_json_num(buf, m->is_repeat ? "hold_step" : "volume_step", m->is_repeat ? 2 : 1, 1, 20);
        if (!m->is_release) volume_command(b, m, up ? step : -step);
        return;
    }
    if (!plg_once(m)) return;
    if (plg_streq(cmd, "Volume")) {
        if (m->value < 0 || m->value > 100) reply(m->id, 0, "This command has a wrong value");
        else volume_command(b, m, 0);
        return;
    }
    if (plg_streq(cmd, "WakeOnLan")) {
        int sent = bar_wake(b) == 0;
        reply(m->id, sent, "The MAC address of the soundbar is not known");
        return;
    }
    if (plg_streq(cmd, "SleepTimer")) {
        char v[16];
        snprintf(v, sizeof(v), "%ld", m->value * 60);
        if (m->value < 0 || m->value > 480) reply(m->id, 0, "This command has a wrong value");
        else job_add(b, m->id, K_SET, F_SLEEP, v, "the sleep timer");
        return;
    }
    static const char *const prefix[] = {"input:", "sound:", "eq:"};
    static const int fn[] = {F_INPUT, F_SOUND, F_EQ};
    for (int i = 0; i < 3; i++) {
        const char *v = cmd + strlen(prefix[i]);
        if (!plg_prefix(cmd, prefix[i])) continue;
        if (!v[0] || strlen(v) >= 32 || strpbrk(v, "|\r\n")) reply(m->id, 0, "This command has a wrong value");
        else if (i == 0 && plg_streq(v, "avsource")) job_add(b, m->id, K_TVSPEAKERS, F_INPUT, "avsource", "");
        else job_add(b, m->id, i == 2 ? K_EQ : K_SET, fn[i], v, "");
        return;
    }
    int cpm = plg_prefix(cmd, "cpm:");
    const char *play = plg_streq(cmd, "Play") ? "play" : plg_streq(cmd, "Pause") ? "pause" : plg_streq(cmd, "Stop") ? "stop" : NULL;
    if (cpm || play || plg_prefix(cmd, "uic:")) {
        char xml[400], own[80];
        if (play) snprintf(own, sizeof(own), "SetPlaybackControl str:playbackcontrol=%s", play);
        const char *why = raw_xml(play ? own : cmd + 4, xml, sizeof(xml));
        job_t *j = why ? NULL : job_add(b, m->id, K_RAW, -1, "", "");
        if (why) reply(m->id, 0, why);
        if (!j) return;
        snprintf(j->raw, sizeof(j->raw), "%s", xml);
        snprintf(j->ep, sizeof(j->ep), "%s", cpm || play ? "CPM" : "UIC");
        return;
    }
    for (const act_t *a = s_acts; a->cmd; a++) {
        if (!plg_streq(a->cmd, cmd)) continue;
        if (a->kind == K_POWER) b->wake_until = 0; /* PowerOff ends it, PowerOn begins again */
        int tv = strcmp(a->cmd, "InputTV") == 0;
        const char *val = tv && b->tv_in[0] ? b->tv_in : a->wam;
        job_t *j = job_add(b, m->id, a->kind, a->fn, val, a->what);
        if (j) j->delta = a->delta;
        return;
    }
    printf("[-] " ID ": unknown command '%s'\n", cmd);
    reply(m->id, 0, "The plugin does not know this command");
}
