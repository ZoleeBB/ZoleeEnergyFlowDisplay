/* Rövidített holdelmélet (Meeus, Astronomical Algorithms, 47–48).
 * A szögek radiánban vannak, a távolság km-ben. A számítás nem foglal memóriát. */
#include "app_moon.h"
#include <math.h>
#include <time.h>

#define RAD (0.017453292519943295)
#define DAY 86400
#define TURN (360 * RAD)

typedef struct {
    double lambda, beta, sun, km, ra, dec, hour, height;
} orbit_t;

static double wrap(double x)
{
    return x - TURN * floor(x / TURN);
}

static double bounded(double x)
{
    return fmax(-1, fmin(1, x));
}

static void orbit(int64_t utc, orbit_t *o)
{
    double d = (utc + 69.0) / DAY - 10957.5;
    double t = d / 36525;
    double l = wrap((218.3164477 + 13.17639648*d - .001579*t*t) * RAD);
    double a = wrap((297.8501921 + 12.19074912*d - .001882*t*t) * RAD);
    double s = wrap((357.5291092 + .98560028*d - .000154*t*t) * RAD);
    double p = wrap((134.9633964 + 13.06499295*d + .008741*t*t) * RAD);
    double f = wrap((93.272095 + 13.22935024*d - .003654*t*t) * RAD);
    double e = 1 - .002516*t;
    o->sun = wrap((280.46646 + .98564736*d + .000303*t*t + (1.914602-.004817*t)*sin(s)
                   + .019993*sin(2*s) + .000289*sin(3*s) - .00569) * RAD);
    /* D, M, M', F és a hosszúság, távolság együtthatói (mikrofok, méter). */
    static const struct { int8_t a,s,p,f; int32_t x,r; } terms[] = {
        {0,0,1,0,6288774,-20905355},{2,0,-1,0,1274027,-3699111},
        {2,0,0,0,658314,-2955968},{0,0,2,0,213618,-569925},
        {0,1,0,0,-185116,48888},{0,0,0,2,-114332,-3149},
        {2,0,-2,0,58793,246158},{2,-1,-1,0,57066,-152138},
        {2,0,1,0,53322,-170733},{2,-1,0,0,45758,-204586},
        {0,1,-1,0,-40923,-129620},{1,0,0,0,-34720,108743},
        {0,1,1,0,-30383,104755},{2,0,0,-2,15327,10321},
        {0,0,1,2,-12528,0},{0,0,1,-2,10980,79661},
        {4,0,-1,0,10675,-34782},{0,0,3,0,10034,-23210},
        {4,0,-2,0,8548,-21636},{2,1,-1,0,-7888,24208},
        {2,1,0,0,-6766,30824},{1,0,-1,0,-5163,-8379},
        {1,1,0,0,4987,-16675},{2,-1,1,0,4036,-12831},
        {2,0,2,0,3994,-10445},{4,0,0,0,3861,-11650},
        {2,0,-3,0,3665,14403},{0,1,-2,0,-2689,-7003},
        {2,0,-1,2,-2602,0},{2,-1,-2,0,2390,10056},
        {1,0,1,0,-2348,6322},{2,-2,0,0,2236,-9884},
        {0,1,2,0,-2120,5751},{0,2,0,0,-2069,0},
        {2,-2,-1,0,2048,-4950},{2,0,1,-2,-1773,4130},
        {2,0,0,2,-1595,0},{4,-1,-1,0,1215,-3958},
        {0,0,2,2,-1110,0},{3,0,-1,0,-892,3258},
        {2,1,1,0,-810,2616},{4,-1,-2,0,759,-1897},
        {0,2,-1,0,-713,-2117},{2,2,-1,0,-700,2354},
        {2,1,-2,0,691,0},{2,-1,0,-2,596,0},
        {4,0,1,0,549,-1423},{0,0,4,0,537,-1117},
        {4,-1,0,0,520,-1571},{1,0,-2,0,-487,-1739},
        {2,1,0,-2,-399,0},{0,0,2,-2,-381,-4421},
        {1,1,1,0,351,0},{3,0,-2,0,-340,0},
        {4,0,-3,0,330,0},{2,-1,2,0,327,0},
        {0,2,1,0,-323,1165},{1,1,-1,0,299,0},
        {2,0,3,0,294,0},{2,0,-1,-2,0,8752}
    };
    double x = 3958*sin((119.75+131.849*t)*RAD) + 1962*sin(l-f)
             + 318*sin((53.09+479264.29*t)*RAD);
    double r = 0;
    for (unsigned i = 0; i < sizeof terms / sizeof *terms; ++i) {
        double arg = terms[i].a*a + terms[i].s*s + terms[i].p*p + terms[i].f*f;
        double scale = terms[i].s ? (terms[i].s * terms[i].s == 4 ? e*e : e) : 1;
        x += scale * terms[i].x * sin(arg);
        r += scale * terms[i].r * cos(arg);
    }
    o->lambda = l + RAD*x/1e6;
    o->km = 385000.56 + r/1000;
    o->beta = RAD*(5.128122*sin(f) + .280602*sin(p+f) + .277693*sin(p-f)
              + .173237*sin(2*a-f) + .055413*sin(2*a-p+f) + .046271*sin(2*a-p-f)
              + .032573*sin(2*a+f) + .017198*sin(2*p+f) + .009266*sin(2*a+p-f)
              + .008822*sin(2*p-f) + .008216*sin(2*a-s-f) + .004324*sin(2*a-2*p-f)
              + .0042*sin(2*a+p+f) - .003359*sin(2*a+s-f) + .002463*sin(2*a-s-p+f));
}

static double horizon(int64_t utc, double lat, double lon, orbit_t *o)
{
    orbit(utc, o);
    double d = utc / 86400.0 - 10957.5;
    double eps = (23.43929 - .000000356*d)*RAD;
    o->ra = atan2(sin(o->lambda)*cos(eps) - tan(o->beta)*sin(eps), cos(o->lambda));
    o->dec = asin(sin(o->beta)*cos(eps) + cos(o->beta)*sin(eps)*sin(o->lambda));
    o->hour = wrap((280.46061837 + 360.98564736629*d + lon)*RAD - o->ra);
    double h = asin(bounded(sin(lat)*sin(o->dec) + cos(lat)*cos(o->dec)*cos(o->hour)));
    o->height = atan2(sin(h) - 6378.14/o->km, cos(h));
    /* Felső perem és szabványos horizontközeli fénytörés. */
    return o->height + asin(1737.4/o->km) + .5667*RAD;
}

static int64_t crossing(int64_t start, int direction, bool above, double lat, double lon)
{
    orbit_t pos;
    int64_t a = start;
    for (int i = 0; i < 72; ++i) {
        int64_t b = a + direction*3600;
        if ((horizon(b, lat, lon, &pos) >= 0) != above) {
            while (direction*(b-a) > 1) {
                int64_t mid = (a+b)/2;
                if ((horizon(mid, lat, lon, &pos) >= 0) == above)
                    a = mid;
                else
                    b = mid;
            }
            return direction > 0 ? b : a;
        }
        a = b;
    }
    return 0;
}

/* Ekliptikai hosszúságkülönbség gyökkeresése a következő együttállásig
 * vagy szembenállásig. A közepes szinodikus hónap csak kezdőbecslés. */
static int64_t phase_time(int64_t now, double phase, double target)
{
    double speed = TURN / 2551442.9;
    int64_t at = now + llround(wrap(target-phase)/speed);
    orbit_t o;
    for (int cycle = 0; cycle < 2; ++cycle) {
        for (int i = 0; i < 9; ++i) {
            orbit(at, &o);
            int delta = (int)lround(remainder(o.lambda-o.sun-target, TURN)/speed);
            if (!delta) break;
            at -= delta;
        }
        if (at > now) break;
        /* Kerekítéskor éppen elért fázis helyett következő ciklus. */
        at += 2551443;
    }
    return at;
}

static int calendar_day(struct tm *v)
{
    int y = v->tm_year + 1899;
    return y*365 + y/4 - y/100 + y/400 + v->tm_yday;
}

void app_moon_update(app_moon_t *m, int64_t utc, bool located, double lat, double lon)
{
    if (utc < 946684800 || utc >= 4102444800LL) {
        *m = (app_moon_t){0};
        return;
    }
    bool reset = !m->stamp || utc < m->stamp || utc-m->stamp > 3600 || located != m->located;
    if (!reset && utc/60 == m->stamp/60) return;
    lat *= RAD;
    orbit_t o;
    bool above = false;
    if (located) {
        above = horizon(utc, lat, lon, &o) >= 0;
        if (reset || m->above != above || (m->set && m->set <= utc) ||
            ((!m->rise || !m->set) && utc/3600 != m->stamp/3600)) {
            m->rise = crossing(utc, above ? -1 : 1, above, lat, lon);
            m->set = m->rise ? crossing(above ? utc : m->rise, 1, true, lat, lon) : 0;
        }
        m->altitude = o.height/RAD;
        m->azimuth = wrap(atan2(sin(o.hour), cos(o.hour)*sin(lat)-tan(o.dec)*cos(lat))+180*RAD)/RAD;
        double eps = (23.43929 - .000000356*(utc/86400.0-10957.5))*RAD;
        double ds = asin(sin(eps)*sin(o.sun));
        double da = atan2(sin(o.sun)*cos(eps), cos(o.sun)) - o.ra;
        double limb = atan2(cos(ds)*sin(da), sin(ds)*cos(o.dec)-cos(ds)*sin(o.dec)*cos(da));
        double parallactic = atan2(sin(o.hour), tan(lat)*cos(o.dec)-sin(o.dec)*cos(o.hour));
        m->angle = limb - parallactic;
    } else {
        orbit(utc, &o);
        m->rise = m->set = 0;
        m->angle = wrap(o.lambda-o.sun) < 180*RAD ? -90*RAD : 90*RAD;
    }
    double phase = wrap(o.lambda-o.sun);
    double separation = acos(bounded(cos(phase)*cos(o.beta)));
    double incidence = atan2(sin(separation), o.km/149597870.7 - cos(separation));
    m->fraction = (1 + cos(incidence))/2;
    m->waxing = phase < 180*RAD;
    m->km = o.km;
    m->located = located;
    m->above = above;
    m->stamp = utc;
    if (reset || m->full <= utc) m->full = phase_time(utc, phase, 180*RAD);
    if (reset || m->next_new <= utc) m->next_new = phase_time(utc, phase, 0);
    time_t now = utc;
    struct tm today, event;
    if (!localtime_r(&now, &today)) return;
    int64_t times[] = {m->rise, m->set, m->full, m->next_new};
    for (int i = 0; i < 4; ++i) {
        /* Ismeretlen hely vagy sarki határeset esetén nincs esemény.
         * Az 1970-es dátum napeltérése hibás BLE-keretet eredményezne. */
        if (!times[i]) {
            m->minutes[i] = m->days[i] = 0;
            continue;
        }
        time_t t = times[i] + 30;
        if (localtime_r(&t, &event)) {
            m->minutes[i] = event.tm_hour*60 + event.tm_min;
            m->days[i] = calendar_day(&event) - calendar_day(&today);
        }
    }
}

int app_moon_size(float km)
{
    return (int)lround(32 + 16*fmax(0, fmin(1, (406700-km)/50300.0)));
}

/* A gömbnormális és a fényirány skalárszorzata adja a terminátort.
 * Azonos domborzati minta minden méretben, külön fázisképek nélkül. */
void app_moon_pixels(uint32_t *pixels, int size, const app_moon_t *m)
{
    static const int8_t terrain[][3] = {
        {-36,-12,35},{-18,-43,26},{24,-27,22},{47,-8,18},{65,-31,10},
        {-42,33,12},{-18,55,9},{30,28,8},{-66,-34,7},{4,3,6},{-9,24,5},
        {21,65,11},{-55,9,7},{55,22,6},{45,-55,5},{-24,9,4}
    };
    float z = 2*m->fraction - 1;
    float h = sqrtf(fmaxf(0, 1-z*z));
    float sx = -sinf(m->angle)*h, sy = -cosf(m->angle)*h;
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            float x = (2*i+1)/(float)size - 1, y = (2*j+1)/(float)size - 1;
            float radius = sqrtf(x*x + y*y);
            float edge = (1-radius)*size*.5f;
            if (edge <= 0) {
                *pixels++ = 0;
                continue;
            }
            float depth = sqrtf(fmaxf(0, 1-radius*radius));
            float light = x*sx + y*sy + z*depth;
            float lit = fminf(1, fmaxf(0, light*size*.6f + .5f));
            int albedo = ((i*17 + j*43 + i*j*7)%17) - 8;
            for (unsigned k = 0; k < sizeof terrain / sizeof *terrain; ++k) {
                float dx = x*100 - terrain[k][0], dy = y*100 - terrain[k][1];
                float r = terrain[k][2], q = dx*dx + dy*dy;
                if (q < r*r) albedo -= k < 5 ? 26 : 39;
                else if (q < 1.5f*r*r && k >= 5) albedo += 20;
            }
            int tone = (int)(44 + lit*(148 + 43*depth) + albedo*(.28f + .72f*lit));
            if (edge < 1.25f) tone = 181;
            uint32_t v = (uint32_t)fminf(241, fmaxf(16, tone));
            uint32_t alpha = (uint32_t)(255*fminf(1, edge));
            *pixels++ = (alpha<<24) | (v<<16) | ((v+5)<<8) | (v+12);
        }
    }
}
