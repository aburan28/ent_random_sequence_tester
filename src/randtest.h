
/*  Random test function prototypes

    A statistic which cannot be computed from the input is returned
    by rt_end() as NaN; test for it with isnan() from <math.h>.  This
    happens to every statistic if no input was supplied, to the
    Monte Carlo value of Pi if fewer than six bytes were supplied,
    and to the serial correlation coefficient if all the samples
    have the same value.  */

extern void rt_init(int binmode);
extern void rt_add(void *buf, int bufl);
extern void rt_end(double *r_ent, double *r_chisq, double *r_mean,
                   double *r_montepicalc, double *r_scc);
