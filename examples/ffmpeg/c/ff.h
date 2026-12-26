/* ff.h: error handling shared by the C examples. */
#pragma once
#include <libavutil/error.h>
#include <stdio.h>
#include <stdlib.h>

/* Evaluate an expression that returns an AVERROR; print the reason and exit when it is negative. */
#define CHECK(x) ({ int r_ = (x); if (r_ < 0) { \
    fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #x, av_err2str(r_)); exit(1); } r_; })
#define NEED(p) ({ __typeof__(p) p_ = (p); if (!p_) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #p); exit(1); } p_; })
