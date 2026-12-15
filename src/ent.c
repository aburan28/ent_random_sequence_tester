/*
        ENT  --  Entropy calculation and analysis of putative
                 random sequences.

        Designed and implemented by John "Random" Walker in May 1985.

        Multiple analyses of random sequences added in December 1985.

        Bit stream analysis added in September 1997.

        Terse mode output, getopt() command line processing,
        optional stdin input, and HTML documentation added in
        October 1998.

        Documentation for the -t (terse output) option added
        in July 2006.

        Replaced table look-up for chi square to probability
        conversion with algorithmic computation in January 2008.

        For additional information and the latest version,
        see https://www.fourmilab.ch/random/

*/

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <errno.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#include "iso8859.h"
#include "randtest.h"

#define FALSE 0
#define TRUE  1

#ifdef M_PI
#define PI       M_PI
#else
#define PI       3.14159265358979323846
#endif

extern double pochisq(const double ax, const int df);

/*  HELP  --  Print information on how to call.  The text goes
              to standard output when it was asked for and to
              standard error when it reports a mistake.  */

static void help(FILE *fo)
{
        fprintf(fo, "ent --  Test randomness of file.  Call with");
        fprintf(fo, "\n            ent [options] [input-file]");
        fprintf(fo, "\n");
        fprintf(fo, "\n        Options:   -b   Treat input as a stream of bits");
        fprintf(fo, "\n                   -c   Print occurrence counts");
        fprintf(fo, "\n                   -f   Fold upper to lower case letters");
        fprintf(fo, "\n                   -t   Terse output in CSV format");
        fprintf(fo, "\n                   -u   Print this message\n");
        fprintf(fo, "\nVersion " VERSION);
        fprintf(fo, "\nBy John Walker");
        fprintf(fo, "\n   https://www.fourmilab.ch/\n");
}

/*  GETOPT  --  Dumb version of getopt for brain-dead Windows.  */

#ifdef _WIN32
static int optind = 1;
static int opterr = 1;                /* Accepted for compatibility; this
                                         getopt never prints messages */
static int optopt = 0;                /* Option letter which was rejected */

static int getopt(int argc, char *argv[], char *opts)
{
    static char *opp = NULL;
    int o;

    while (opp == NULL) {
        if ((optind >= argc) || (*argv[optind] != '-')) {
           return -1;
        }
        opp = argv[optind] + 1;
        optind++;
        if (*opp == 0) {
            opp = NULL;
        }
    }
    o = *opp++;
    if (*opp == 0) {
        opp = NULL;
    }
    if (strchr(opts, o) == NULL) {
        optopt = o;
        return '?';
    }
    return o;
}
#endif

/*  Main program  */

int main(int argc, char *argv[])
{
        int i, oc, opt;
        long ccount[256];             /* Bins to count occurrences of values */
        long totalc = 0;              /* Total character count */
        char *samp;
        double montepi, chip,
               scc, ent, mean, chisq;
        FILE *fp = stdin;
        int counts = FALSE,           /* Print character counts */
            fold = FALSE,             /* Fold upper to lower */
            binary = FALSE,           /* Treat input as a bitstream */
            terse = FALSE;            /* Terse (CSV format) output */

        /* "?" is deliberately absent from the option string.  getopt()
           returns '?' both for "-?" and for an option it does not know,
           leaving the letter it saw in optopt, which lets us tell a
           request for help from a mistake. */

        opterr = 0;                   /* We print our own messages */
        while ((opt = getopt(argc, argv, "bcftuvBCFTUV")) != -1) {
            switch (toISOlower(opt)) {
                 case 'b':
                    binary = TRUE;
                    break;

                 case 'c':
                    counts = TRUE;
                    break;

                 case 'f':
                    fold = TRUE;
                    break;

                 case 't':
                    terse = TRUE;
                    break;

                 case 'u':
                 case 'v':
                    help(stdout);
                    return 0;

                 case '?':
                    if (optopt == '?') {
                       help(stdout);
                       return 0;
                    }
                    fprintf(stderr, "ent: unknown option -%c\n\n", optopt);
                    help(stderr);
                    return 2;
            }
        }
        if (optind < argc) {
           if (optind != (argc - 1)) {
              fprintf(stderr, "Duplicate file name.\n");
              help(stderr);
              return 2;
           }
           if ((fp = fopen(argv[optind], "rb")) == NULL) {
              fprintf(stderr, "Cannot open file %s\n", argv[optind]);
              return 2;
           }
        }

#ifdef _WIN32

            /** Warning!  On systems which distinguish text mode and
                binary I/O (MS-DOS, Macintosh, etc.) the modes in the open
                statement for "fp" should have forced the input file into
                binary mode.  But what if we're reading from standard
                input?  Well, then we need to do a system-specific tweak
                to make sure it's in binary mode.  While we're at it,
                let's set the mode to binary regardless of however fopen
                set it.

                The following code, conditional on _WIN32, sets binary
                mode using the method prescribed by Microsoft Visual C 7.0
                ("Monkey C"); this may require modification if you're
                using a different compiler or release of Monkey C.      If
                you're porting this code to a different system which
                distinguishes text and binary files, you'll need to add
                the equivalent call for that system. */

            _setmode(_fileno(fp), _O_BINARY);
#endif

        samp = binary ? "bit" : "byte";
        memset(ccount, 0, sizeof ccount);

        /* Initialise for calculations */

        rt_init(binary);

        /* Scan input file and count character occurrences */

        while ((oc = fgetc(fp)) != EOF) {
           unsigned char ocb;

           if (fold && isISOalpha(oc) && isISOupper(oc)) {
              oc = toISOlower(oc);
           }
           ocb = (unsigned char) oc;
           totalc += binary ? 8 : 1;
           if (binary) {
            int b;
            unsigned char ob = ocb;

            for (b = 0; b < 8; b++) {
                ccount[ob & 1]++;
                ob >>= 1;
            }
           } else {
               ccount[ocb]++;         /* Update counter for this bin */
           }
           rt_add(&ocb, 1);
        }

        /* fgetc() returns EOF both at the end of the input and when a
           read fails.  Results computed from part of the input would be
           indistinguishable from results for all of it, so a read error
           is reported and nothing is printed. */

        if (ferror(fp)) {
           fprintf(stderr, "ent: error reading %s: %s\n",
              (optind < argc) ? argv[optind] : "standard input",
              strerror(errno));
           return 2;
        }
        fclose(fp);

        /* None of the statistics is defined for an empty input: say so
           and fail, rather than print the result of dividing by zero. */

        if (totalc == 0) {
           fprintf(stderr, "ent: input is empty; there is nothing to test.\n");
           return 1;
        }

        /* Complete calculation and return sequence metrics.  A metric
           which cannot be computed from this input is returned as NaN;
           terse mode prints it as "nan". */

        rt_end(&ent, &chisq, &mean, &montepi, &scc);

        if (terse) {
           printf("0,File-%ss,Entropy,Chi-square,Mean,Monte-Carlo-Pi,Serial-Correlation\n",
              binary ? "bit" : "byte");
           printf("1,%ld,%f,%f,%f,%f,%f\n",
              totalc, ent, chisq, mean, montepi, scc);
        }

        /* Calculate probability of observed distribution occurring from
           the results of the Chi-Square test */

        chip = pochisq(chisq, (binary ? 1 : 255));

        /* Print bin counts if requested */

        if (counts) {
           if (terse) {
              printf("2,Value,Occurrences,Fraction\n");
           } else {
              printf("Value Char Occurrences Fraction\n");
           }
           for (i = 0; i < (binary ? 2 : 256); i++) {
              if (terse) {
                 printf("3,%d,%ld,%f\n", i,
                    ccount[i], ((double) ccount[i] / totalc));
              } else {
                 if (ccount[i] > 0) {
                    printf("%3d   %c   %10ld   %f\n", i,
                       /* The following expression shows ISO 8859-1
                          Latin1 characters and blanks out other codes.
                          The test for ISO space replaces the ISO
                          non-blanking space (0xA0) with a regular
                          ASCII space, guaranteeing it's rendered
                          properly even when the font doesn't contain
                          that character, which is the case with many
                          X fonts. */
                       (!isISOprint(i) || isISOspace(i)) ? ' ' : i,
                       ccount[i], ((double) ccount[i] / totalc));
                 }
              }
           }
           if (!terse) {
              printf("\nTotal:    %10ld   %f\n\n", totalc, 1.0);
           }
        }

        /* Print calculated results */

        if (!terse) {
           printf("Entropy = %f bits per %s.\n", ent, samp);
           printf("\nOptimum compression would reduce the size\n");
           printf("of this %ld %s file by %d percent.\n\n", totalc, samp,
                    (short) ((100 * ((binary ? 1 : 8) - ent) /
                              (binary ? 1.0 : 8.0))));
           printf(
              "Chi square distribution for %ld samples is %1.2f, and randomly\n",
              totalc, chisq);
           if (chip < 0.0001) {
              printf("would exceed this value less than 0.01 percent of the times.\n\n");
           } else if (chip > 0.9999) {
              printf("would exceed this value more than 99.99 percent of the times.\n\n");
           } else {
              printf("would exceed this value %1.2f percent of the times.\n\n",
                 chip * 100);
           }
           printf(
              "Arithmetic mean value of data %ss is %1.4f (%.1f = random).\n",
              samp, mean, binary ? 0.5 : 127.5);
           printf("Monte Carlo value for Pi is ");
           if (isnan(montepi)) {
              printf("undefined (fewer than 6 bytes of input).\n");
           } else {
              printf("%1.9f (error %1.2f percent).\n",
                 montepi, 100.0 * (fabs(PI - montepi) / PI));
           }
           printf("Serial correlation coefficient is ");
           if (isnan(scc)) {
              printf("undefined (all values equal!).\n");
           } else {
              printf("%1.6f (totally uncorrelated = 0.0).\n", scc);
           }
        }

        return 0;
}
