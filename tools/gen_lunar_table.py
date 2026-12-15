#!/usr/bin/env python3
"""Generate the lunisolar calendar tables of GUI/Lunar.c for a time zone.

The Chinese calendar is computed for UTC+8 and the Vietnamese one for UTC+7,
so a new moon or solar term close to midnight can fall on different days and
shift a month (or, rarely, Tet) by one day or one month.

Astronomical algorithm by Ho Ngoc Duc (https://www.informatik.uni-leipzig.de/~duc/amlich/),
after Jean Meeus, "Astronomical Algorithms".

    python3 tools/gen_lunar_table.py --tz 7 --name vi        # print C tables
    python3 tools/gen_lunar_table.py --tz 8 --check GUI/Lunar.c   # compare with the existing tables
"""
import argparse
import math
import re

FIRST_YEAR, LAST_YEAR = 1998, 2051  # the years held by the tables in Lunar.c


def jd_from_date(dd, mm, yy):
    a = (14 - mm) // 12
    y = yy + 4800 - a
    m = mm + 12 * a - 3
    return dd + (153 * m + 2) // 5 + 365 * y + y // 4 - y // 100 + y // 400 - 32045


def jd_to_date(jd):
    a = jd + 32044
    b = (4 * a + 3) // 146097
    c = a - (b * 146097) // 4
    d = (4 * c + 3) // 1461
    e = c - (1461 * d) // 4
    m = (5 * e + 2) // 153
    return e - (153 * m + 2) // 5 + 1, m + 3 - 12 * (m // 10), b * 100 + d - 4800 + m // 10


def new_moon(k):
    T = k / 1236.85
    T2, T3 = T * T, T * T * T
    dr = math.pi / 180
    jd1 = 2415020.75933 + 29.53058868 * k + 0.0001178 * T2 - 0.000000155 * T3
    jd1 += 0.00033 * math.sin((166.56 + 132.87 * T - 0.009173 * T2) * dr)
    M = 359.2242 + 29.10535608 * k - 0.0000333 * T2 - 0.00000347 * T3
    Mpr = 306.0253 + 385.81691806 * k + 0.0107306 * T2 + 0.00001236 * T3
    F = 21.2964 + 390.67050646 * k - 0.0016528 * T2 - 0.00000239 * T3
    C1 = (0.1734 - 0.000393 * T) * math.sin(M * dr) + 0.0021 * math.sin(2 * dr * M)
    C1 += -0.4068 * math.sin(Mpr * dr) + 0.0161 * math.sin(dr * 2 * Mpr)
    C1 -= 0.0004 * math.sin(dr * 3 * Mpr)
    C1 += 0.0104 * math.sin(dr * 2 * F) - 0.0051 * math.sin(dr * (M + Mpr))
    C1 += -0.0074 * math.sin(dr * (M - Mpr)) + 0.0004 * math.sin(dr * (2 * F + M))
    C1 += -0.0004 * math.sin(dr * (2 * F - M)) - 0.0006 * math.sin(dr * (2 * F + Mpr))
    C1 += 0.0010 * math.sin(dr * (2 * F - Mpr)) + 0.0005 * math.sin(dr * (2 * Mpr + M))
    if T < -11:
        deltat = 0.001 + 0.000839 * T + 0.0002261 * T2 - 0.00000845 * T3 - 0.000000081 * T * T3
    else:
        deltat = -0.000278 + 0.000265 * T + 0.000262 * T2
    return jd1 + C1 - deltat


def sun_longitude(jdn):
    T = (jdn - 2451545.0) / 36525
    T2 = T * T
    dr = math.pi / 180
    M = 357.52910 + 35999.05030 * T - 0.0001559 * T2 - 0.00000048 * T * T2
    L0 = 280.46645 + 36000.76983 * T + 0.0003032 * T2
    DL = (1.914600 - 0.004817 * T - 0.000014 * T2) * math.sin(dr * M)
    DL += (0.019993 - 0.000101 * T) * math.sin(dr * 2 * M) + 0.000290 * math.sin(dr * 3 * M)
    L = (L0 + DL) * dr
    return L - math.pi * 2 * math.floor(L / (math.pi * 2))


def new_moon_day(k, tz):
    return math.floor(new_moon(k) + 0.5 + tz / 24)


def sun_segment(day_number, tz):
    return math.floor(sun_longitude(day_number - 0.5 - tz / 24) / math.pi * 6)


def lunar_month11(yy, tz):
    off = jd_from_date(31, 12, yy) - 2415021
    k = math.floor(off / 29.530588853)
    nm = new_moon_day(k, tz)
    if sun_segment(nm, tz) >= 9:
        nm = new_moon_day(k - 1, tz)
    return nm


def leap_month_offset(a11, tz):
    k = math.floor((a11 - 2415021.076998695) / 29.530588853 + 0.5)
    i = 1
    arc = sun_segment(new_moon_day(k + i, tz), tz)
    while True:
        last = arc
        i += 1
        arc = sun_segment(new_moon_day(k + i, tz), tz)
        if arc == last or i >= 14:
            break
    return i - 1


def lunar_year(yy, tz):
    """Months of lunar year yy: [(first day as JDN, month number, is_leap)]."""
    months = []
    for base in (yy - 1, yy):
        a11 = lunar_month11(base, tz)
        b11 = lunar_month11(base + 1, tz)
        k = math.floor(0.5 + (a11 - 2415021.076998695) / 29.530588853)
        leap_off = leap_month_offset(a11, tz) if b11 - a11 > 365 else None
        for i in range(0, 14):
            start = new_moon_day(k + i, tz)
            if start >= b11:
                break
            month = i + 11
            leap = False
            if leap_off is not None and i >= leap_off:
                month -= 1
                leap = i == leap_off
            month = (month - 1) % 12 + 1
            # months 11 and 12 belong to the lunar year that started before `base + 1`'s Tet
            year = base if month >= 11 else base + 1
            if year == yy:
                months.append((start, month, leap))
    months.sort()
    return months


def tables(tz):
    month_days, new_year = {}, {}
    for yy in range(FIRST_YEAR, LAST_YEAR + 1):
        months = lunar_year(yy, tz)
        nxt = lunar_year(yy + 1, tz)[0][0]
        starts = [m[0] for m in months] + [nxt]
        bits, leap = 0, 0
        for i, (start, month, is_leap) in enumerate(months):
            if starts[i + 1] - start == 30:
                bits |= 1 << (12 - i)
            if is_leap:
                leap = month
        month_days[yy] = bits | (leap << 13)
        d, m, y = jd_to_date(months[0][0])
        new_year[yy] = (y << 9) | (m << 5) | d
    return month_days, new_year


def read_existing(path, name):
    src = open(path, encoding="utf-8").read()
    body = src[src.index(f"{name}[] = {{"):]
    body = body[: body.index("/*")]
    return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{8}", body)]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tz", type=int, default=7, help="hours east of UTC (7: Vietnam, 8: China)")
    parser.add_argument("--name", default="vi", help="suffix of the generated C arrays")
    parser.add_argument("--check", metavar="Lunar.c", help="compare with the tables in this file instead of printing")
    args = parser.parse_args()

    month_days, new_year = tables(args.tz)
    years = range(FIRST_YEAR, LAST_YEAR + 1)
    if args.check:
        old_days = read_existing(args.check, "lunar_month_days")
        old_ny = read_existing(args.check, "solar_1_1")
        bad = [y for i, y in enumerate(years) if old_days[i] != month_days[y] or old_ny[i] != new_year[y]]
        print(f"{len(years) - len(bad)}/{len(years)} years match" + (f", differences: {bad}" if bad else ""))
        return 1 if bad else 0

    def dump(name, values):
        print(f"const uint32_t {name}_{args.name}[] = {{\n    1997,")
        vals = [f"0x{values[y]:08X}" for y in years]
        for i in range(0, len(vals), 9):
            print("    " + ", ".join(vals[i:i + 9]) + ",")
        print("};\n")

    print(f"/* {FIRST_YEAR} ~ {LAST_YEAR}, UTC+{args.tz}; generated by tools/gen_lunar_table.py */")
    dump("lunar_month_days", month_days)
    dump("solar_1_1", new_year)


if __name__ == "__main__":
    raise SystemExit(main())
