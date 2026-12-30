#ifndef DARLING_SETTIMEOFDAY_H
#define DARLING_SETTIMEOFDAY_H

struct bsd_timeval;
struct timezone;

long sys_settimeofday(struct bsd_timeval* tv, struct timezone* tz);

#endif // DARLING_SETTIMEOFDAY_H
