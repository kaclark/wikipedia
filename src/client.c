// Freestanding WebAssembly. Imports are browser capabilities exposed by host.js.
#define EXPORT(name) __attribute__((export_name(#name)))
extern int read_num(const char *selector, const char *attr);
extern void set(const char *selector, const char *attr, const char *value);
extern void set_num(const char *selector, const char *attr, int value);
extern void svg_point(const char *selector, int x, int y);
extern void view(double x, double y, double w, double h);
extern void focus_input(void);
extern void cycle_reading(int sets, int step);
extern void sync_theme(int dark);
extern int load(const char *key);
extern void store(const char *key, int value);
extern void suggest(int delay);
extern void offline(int op);
extern double sin(double);
extern double cos(double);

static int size, night, index, downloaded, busy;
static double scale = 1, pan_x, pan_y;
static int eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
static char *id(char prefix, int i) {
    static char buf[9];
    char *p = buf + 8;
    do {
        *--p = '0' + i % 10;
        i /= 10;
    } while (i);
    *--p = prefix;
    *--p = '#';
    return p;
}
static void project(void) {
    double w = 900 / scale, h = 620 / scale;
    view(450 + pan_x - w / 2, 310 + pan_y - h / 2, w, h);
}
static void layout(void) {
    int count = read_num("#graph", "data-total"), saved = read_num("#graph", "data-sources");
    if (count <= 0 || count > 21 || saved < 1 || saved > count)
        return;
    double x[21], y[21];
    x[0] = 450;
    y[0] = 305;
    for (int i = 1; i < count; i++) {
        int inner = i < saved && count > saved;
        int offset = (i < saved ? i - 1 : i - saved), num = i < saved ? saved - 1 : count - saved;
        double angle = 6.28318530718 * (offset + (inner ? .5 : 0)) / num;
        x[i] = 450 + (inner ? 192 : 358) * cos(angle);
        y[i] = 304 + (inner ? 130 : 240) * sin(angle);
    }
    for (int i = 0; i < count; i++)
        svg_point(id('n', i), x[i], y[i]);
    for (int e = 0; e < 200; e++) {
        char *sel = id('e', e);
        int i = read_num(sel, "data-from");
        if (i < 0)
            break;
        int j = read_num(sel, "data-to");
        if (j < 0 || i >= count || j >= count || i == j)
            continue;
        double dx = x[j] - x[i], dy = y[j] - y[i], dist = __builtin_sqrt(dx * dx + dy * dy);
        double r = ((j == 0) ? 28 : (j < saved ? 20 : 16)) / dist;
        double a = dy * 3 / dist, b = dx * 3 / dist;
        set_num(sel, "x1", x[i] + a);
        set_num(sel, "y1", y[i] - b);
        set_num(sel, "x2", x[j] - dx * r + a);
        set_num(sel, "y2", y[j] - dy * r - b);
    }
}
static void appearance(void) {
    sync_theme(night);
    set_num("html", "data-size", size);
}
// Called in the document head and on history restores, before layout work.
EXPORT(restore) void restore(int system_dark) {
    int preference = load("night");
    night = preference < 0 ? system_dark : !!preference;
    size = load("size");
    appearance();
}
EXPORT(init) void init(void) {
    appearance();
    layout();
    offline(0);
}
EXPORT(drag) void drag(double dx, double dy) {
    pan_x -= dx / scale;
    pan_y -= dy / scale;
    project();
}
EXPORT(input) void input(int len) {
    set("#suggestions", "hidden", "");
    suggest(len >= 2 ? 280 : 0);
}
EXPORT(result) void result(int ok) {
    if (ok)
        set("#suggestions", "hidden", 0);
}
EXPORT(status) void status(int state) {
    busy = 0;
    downloaded = state == 1;
    set("#download span", "textContent",
        state < 0    ? "Retry download"
        : downloaded ? "On device"
                     : "Read offline");
    set("#download", "title",
        downloaded ? "Remove offline copy" : "Download article text to this device");
}
EXPORT(action) void action(const char *key) {
    if (eq(key, "theme")) {
        night = !night;
        store("night", night);
        sync_theme(night);
    } else if (eq(key, "larger") || eq(key, "smaller")) {
        size += eq(key, "larger") ? 1 : -1;
        size = size > 3 ? 3 : size < -2 ? -2 : size;
        store("size", size);
        appearance();
    } else if (eq(key, "next") || eq(key, "previous")) {
        const char *slides[] = {"#slide0", "#slide1", "#slide2"};
        set(slides[index], "hidden", "");
        index = (index + (eq(key, "next") ? 1 : 2)) % 3;
        set(slides[index], "hidden", 0);
    } else if (eq(key, "leftTab") || eq(key, "rightTab"))
        cycle_reading(0, eq(key, "leftTab") ? -1 : 1);
    else if (eq(key, "prevSet") || eq(key, "nextSet"))
        cycle_reading(1, eq(key, "prevSet") ? -1 : 1);
    else if (eq(key, "focus"))
        focus_input();
    else if (eq(key, "dismiss"))
        input(0);
    else if (eq(key, "download") && !busy) {
        busy = 1;
        set("#download span", "textContent", downloaded ? "Removing…" : "Downloading…");
        offline(downloaded ? 2 : 1);
    } else {
        if (eq(key, "in") && scale < 4)
            scale *= 1.25;
        if (eq(key, "out") && scale > .6)
            scale /= 1.25;
        if (eq(key, "reset")) {
            scale = 1;
            pan_x = pan_y = 0;
        }
        project();
    }
}
static char buffer[48];
EXPORT(address) char *address(void) {
    return buffer;
}

// Positions use pixels for the same layout, basis points after a resize.
EXPORT(resume) int resume(int y, int width, int progress, int viewport, int range) {
    if (width != viewport && progress > 0)
        return (int)((long long)range * progress / 10000);
    return y < range ? y : range;
}
EXPORT(progress) int reading_progress(int y, int range) {
    if (y <= 0 || range <= 0)
        return 0;
    if (y >= range)
        return 10000;
    return (int)((long long)y * 10000 / range);
}

EXPORT(position) void position(int percent, int section) {
    static int last = -1;
    set_num("#progress", "value", percent);
    if (last == section)
        return;
    if (last >= 0)
        set(id('t', last), "aria-current", 0);
    last = section;
    if (last >= 0)
        set(id('t', last), "aria-current", "location");
}
