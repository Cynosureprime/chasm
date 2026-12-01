#include <stdio.h>
#include <stdlib.h>
#include <getopt.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/types.h>
#include <Judy.h>

#ifdef ICONV
#include <iconv.h>
#endif
#ifdef WIN
#include <fcntl.h>
#endif

#define MAXLINE 20000    /* maximum line length */

/*
 *$Log: chasm.c,v $
 *Revision 1.7  2026/12/01 02:11:59  dlr
 *UTF-8: cut, file and write by character; accept $HEX[] input reliably; fix the -s overflow.
 *
 *A line that is well-formed UTF-8 with no control byte is text, and its unit is the character; any other line is binary and its unit the byte, as before. `char c` was signed, so every byte from 0x80 up counted as a control byte and every UTF-8 line was written as $HEX[] and kept out of the rule files. The midpoint, -m, -r, -l and the positional split count units, so no part splits a character. Parts are filed by the unit at the cut, in a JudyL of groups instead of four 256-entry arrays: bytes and ASCII keep the %03d names, a character from U+0080 up is named U+XXXX, so CP1252 e-acute (233) and UTF-8 (U+00E9) are filed apart and Greek no longer joins Cyrillic through a shared byte. -o takes a decimal (byte in binary lines, code point in text), U+XXXX or the character itself. UTF-8 parts become ^/$ rules, one per byte; binary parts left out of the rule files are counted on stderr.
 *
 *$HEX[] input: decoded only when the line ends in ']' with an even number of hex digits, else taken literally (len > 8 took $HEX[41] literally and decoded $HEX[zz] to nothing); an empty payload is skipped; the decoded line is text or binary by its own bytes, so $HEX[] of a UTF-8 list gives the same files as the list. get32's uint64 loads go through memcpy (misaligned, undefined, UBSan).
 *
 *-s: the sort array was sized by input lines but one file can hold 2*range+1 parts per line; two lines of "aaaa" with -s -r 2 overflowed the heap (ASan). It grows as needed.
 *
 *ASCII output is byte-identical to 1.6 for "", -r 2 -c, -a -s -r 2, -r 2 -k 1 -c and -o 121 -c, as are CP1251 and CP1252 lists. 12,000 UTF-8 passwords, -r 2 -c, joined L x R against 3,000 targets: 810,241 candidates / 2,479 found (after rehex -u) -> 354,315 / 2,809 as written; 0 invalid joins, 0 $HEX[] lines, 0 files mixing cut characters. ASan and UBSan clean on random binary, empty input, $HEX[] edge cases and the full lists.
 *
 *Revision 1.6  2026/12/01 02:11:41  dlr
 *Imported from Cynosureprime/chasm 8031235 (2018-04-17), which carries revision 1.6 of 2016-11-18. No RCS file existed on this host.
 *
 *Revision 1.6  2016/11/18 14:42:30  waffle
 *Add new options from blazer, clean code, remove zero-length files.
 *
 *Revision 1.3  2016/11/18 02:05:10  waffle
 *Add rule generation
 *
 *Revision 1.2  2016/11/18 01:33:04  waffle
 *Added option processing, sorting, etc.
 *
 *Revision 1.1  2016/11/17 15:31:54  waffle
 *Initial revision
 *
 *
 */


/* Parts are filed by the unit at the cut: a character in a line that is
 * UTF-8 text, a byte in a binary line.  One group per key; keys below
 * UKEY are byte values (and ASCII characters), which keep the %03d file
 * names, and a character from U+0080 up is UKEY | code point, named
 * U+XXXX.  A CP1252 e-acute (byte 233) and a UTF-8 one (U+00E9) are filed
 * apart: a join across encodings matches nothing. */
#define UKEY 0x1000000
struct Group {
  Pvoid_t Left, Right, Lefthex, Righthex;
};
Pvoid_t Groups;     /* JudyL: key -> struct Group * */
Pvoid_t Words;
struct Sort {
  Word_t count;
  char *line;
} *Tsort;

unsigned char trhex[] = {
    17, 16, 16, 16, 16, 16, 16, 16, 16, 16, 17, 16, 16, 17, 16, 16, /* 00-0f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 10-1f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 20-2f */
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 16, 16, 16, 16, 16, 16, /* 30-3f */
    16, 10, 11, 12, 13, 14, 15, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 40-4f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 50-5f */
    16, 10, 11, 12, 13, 14, 15, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 60-6f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 70-7f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 80-8f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* 90-9f */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* a0-af */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* b0-bf */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* c0-cf */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* d0-df */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, /* e0-ef */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};/* f0-ff */

static int xsort(const void *p1, const void *p2) {
  struct Sort *pa = (struct Sort *) p1;
  struct Sort *pb = (struct Sort *) p2;
  return (pb->count - pa->count);
}

static int get32(char *iline, unsigned char *dest, int len) {
  unsigned char c, c1, c2, *line = iline;
  int cnt;
  unsigned char *tdest;
  uint64_t *curi, i;

  cnt = 0;
  while ((c = *line++)) {
    c1 = trhex[c];
    c2 = trhex[*line];
    if (c1 > 16 || c2 > 16)
      break;
    if (c1 < 16 && c2 < 16) {
      tdest = dest;
      cnt = 1;
      *tdest++ = (c1 << 4) + c2;
      line++;
      curi = (uint64_t *) line;
      while (1) {
        /* memcpy, not *curi: the digits are not 8-byte aligned, and a
         * misaligned uint64_t load is undefined (and faults on a
         * strict-alignment CPU).  Compilers emit the same single load. */
        memcpy(&i, curi++, sizeof(i));
        c1 = trhex[(i & 255)];
        c2 = trhex[(i >> 8) & 255];
        if (c1 > 15 || c2 > 15 || cnt >= len)
          goto get32_exit;
        *tdest++ = (c1 << 4) + c2;
        cnt++;
        i >>= 16;
        c1 = trhex[(i & 255)];
        c2 = trhex[(i >> 8) & 255];
        if (c1 > 15 || c2 > 15 || cnt >= len)
          goto get32_exit;
        *tdest++ = (c1 << 4) + c2;
        cnt++;
        i >>= 16;
        c1 = trhex[(i & 255)];
        c2 = trhex[(i >> 8) & 255];
        if (c1 > 15 || c2 > 15 || cnt >= len)
          goto get32_exit;
        *tdest++ = (c1 << 4) + c2;
        cnt++;
        i >>= 16;
        c1 = trhex[(i & 255)];
        c2 = trhex[(i >> 8) & 255];
        if (c1 > 15 || c2 > 15 || cnt >= len)
          goto get32_exit;
        *tdest++ = (c1 << 4) + c2;
        cnt++;
      }
    }
  }
  get32_exit:
  return (cnt);
}

char *prhex(unsigned char *hex, char *out, int len) {
  char *ob;
  static char hextab[16] = "0123456789abcdef";
  int x;
  unsigned char v;

  ob = out;
  for (x = 0; x < len / 2; x++) {
    v = *hex++;
    *ob++ = hextab[(v >> 4) & 0xf];
    *ob++ = hextab[v & 0xf];
  }
  *ob = 0;
  return (out);
}

/* Length of the well-formed UTF-8 sequence at s, or 0 (overlong,
 * surrogate, out of range, truncated). */
static int u8len(const unsigned char *s, int len, uint32_t *cp) {
  unsigned char c = s[0];
  if (c < 0x80) { *cp = c; return 1; }
  if (c >= 0xC2 && c <= 0xDF && len >= 2 && (s[1] & 0xC0) == 0x80) {
    *cp = ((c & 0x1F) << 6) | (s[1] & 0x3F);
    return 2;
  }
  if ((c & 0xF0) == 0xE0 && len >= 3 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    *cp = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    if (*cp < 0x800 || (*cp >= 0xD800 && *cp <= 0xDFFF)) return 0;
    return 3;
  }
  if (c >= 0xF0 && c <= 0xF4 && len >= 4 && (s[1] & 0xC0) == 0x80 &&
      (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    *cp = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    if (*cp < 0x10000 || *cp > 0x10FFFF) return 0;
    return 4;
  }
  return 0;
}

static struct Group *group(Word_t key) {
  Word_t *PV;
  JLI(PV, Groups, key);
  if (*PV == 0) {
    *PV = (Word_t) calloc(1, sizeof(struct Group));
    if (*PV == 0) {
      fprintf(stderr, "Out of memory\n");
      exit(1);
    }
  }
  return (struct Group *) *PV;
}

/* Output file name for a group key */
static void gname(char *out, const char *base, Word_t key, const char *suffix) {
  if (key < UKEY)
    sprintf(out, "%s.%03d%s", base, (int) key, suffix);
  else
    sprintf(out, "%s.U+%04X%s", base, (unsigned) (key & (UKEY - 1)), suffix);
}

/* -o: a number matches a byte in a binary line and a code point in text;
 * a character or U+XXXX matches a code point only. */
static int ordmatch(Word_t key, int ord, int ordtext, int binary) {
  if (binary)
    return !ordtext && key == (Word_t) ord;
  return key == ((ord < 0x80) ? (Word_t) ord : (UKEY | (Word_t) ord));
}

static void tsort_room(size_t *cap, size_t need) {
  if (need < *cap) return;
  *cap = *cap ? *cap * 2 : 1024;
  if (*cap <= need) *cap = need + 1;
  Tsort = realloc(Tsort, *cap * sizeof(struct Sort));
  if (!Tsort) {
    fprintf(stderr, "Can't sort, out of memory\n");
    exit(1);
  }
}

int main(int argc, char *argv[]) {
  FILE *FO1, *FO2;
  char buf[MAXLINE + 128], dbuf[(MAXLINE + 128) * 5], obuf[(MAXLINE + 128) * 5], *s;
  unsigned char c;    /* unsigned: a signed char made every byte from 0x80 up
                         a control byte, so every UTF-8 line was binary */
  int uoff[MAXLINE + 2], nunits, u;  /* byte offset of each unit */
  Word_t ukey[MAXLINE + 2];          /* group key of each unit */
  uint32_t cp;
  int ordtext;                       /* -o given as a character or U+XXXX */
  size_t tsortcap = 0, binparts = 0;
  struct Group *G;
  Word_t gkey;
  char *in, *out, *progname;
  size_t linecnt = 0;
#ifdef ICONV
  size_t inlen, outlen;
#endif
  unsigned char v;
  int len, hexflag, midflag, lenflag, x, opt, analfreq, dosort, curlen, dorule, ordflag, ordchar, maxlen, keepOccur;
  size_t tlen;
  Word_t *PV, rc, memsum;

#ifdef ICONV
  iconv_t utf, cp1252;
#endif

#ifdef WIN
  setmode (0, O_BINARY);
#endif

  midflag = 1;
  ordflag = 0;
  memsum = 0;
  lenflag = 0;
  maxlen = 0;
  keepOccur = 0;
  dorule = analfreq = ordchar = dosort = ordtext = 0;

  progname = argv[0];
  while ((opt = getopt(argc, argv, "acsm:r:o:l:k:")) != -1) {
    switch (opt) {
      case 'a':
        printf("Analyze frequency of word parts\n");
        analfreq = 1;
        break;
      case 'c':
        printf("Create rule files for each left/right word lists\n");
        dorule = 1;
        break;
      case 's':
        printf("Sort by analyzed frequency of parts\n");
        dosort = 1;
        break;
      case 'o':
        /* A number is a byte in a binary line and a code point in text;
         * "U+XXXX" or a character is a code point, in text only. */
        if (*optarg >= '0' && *optarg <= '9')
          ordchar = atoi(optarg);
        else if ((optarg[0] == 'U' || optarg[0] == 'u') && optarg[1] == '+') {
          ordchar = (int) strtol(optarg + 2, NULL, 16);
          ordtext = 1;
        } else {
          int n = u8len((unsigned char *) optarg, strlen(optarg), &cp);
          if (n == 0 || optarg[n] != 0) {
            fprintf(stderr, "Invalid decimal or character specified for ordchar: %s\n", optarg);
            exit(1);
          }
          ordchar = cp;
          ordtext = (cp >= 0x80);
        }
        if (ordchar < 0 || ordchar > 0x10FFFF) {
          fprintf(stderr, "Invalid decimal or character specified for ordchar: %s\n", optarg);
          exit(1);
        }
        if (ordchar < 128)
          printf("Only output specific ordinal split character: %c (%d)\n", ordchar, ordchar);
        else
          printf("Only output specific split character: U+%04X (%d)\n", ordchar, ordchar);
        ordflag = 1;
        break;
      case 'l':
        maxlen = atoi(optarg);
        if (maxlen <= 0 || maxlen > MAXLINE) {
          fprintf(stderr, "Invalid maximum length: %s\n", optarg);
          exit(1);
        }
        printf("Skip processing all strings longer than %s characters\n", optarg);

        break;
      case 'k':
        printf("Ignore splits with occurrence less than %s\n", optarg);
        keepOccur = atoi(optarg);
        break;
      case 'm':
        midflag = 0;
        lenflag = atoi(optarg);
        if (lenflag <= 0 || lenflag > MAXLINE) {
          fprintf(stderr, "Invalid midpoint specified: %s\n", optarg);
          exit(1);
        }
        printf("Midpoint set to %d characters\n", lenflag);
        break;
      case 'r':
        midflag = 1;
        lenflag = atoi(optarg);
        if (lenflag <= 0 || lenflag > MAXLINE) {
          fprintf(stderr, "Invalid range specified: %s\n", optarg);
          exit(1);
        }
        printf("Midpoint range is +/- %d characters\n", lenflag);
        break;
      default:
      usage:
        printf("Usage %s [-a] [-s] [-m splitpoint] [-r range] [-o charcode] [-l maxLen] [-k minOccur] basefilename\n\n", progname);
        printf("-a will output the frequency analysis of each word part to the output\nfile.  Primarily used for detailed analysis of data\n\n");
        printf("-c creates rule files out of each of the left/right files.  Use with\nany of the other switches.\n\n");
        printf("-s sorts the output data by frequency - highest frequency first\n\n");
        printf("-m changes from half of each word to an absolute character position\n\n");
        printf("-r allows a range around the half-word point\n\n");
        printf("-o only split and output on this character: a decimal number (a byte\nin a binary line, a code point in text), U+XXXX, or the character itself\n\n");
        printf("-l limit the max string length, strings longer than this value will not be split\n\n");
        printf("-k keep split half if there are more than X instances\n\n");
        printf("The base file name/path is used for each of the output files, by\nappending .###L and .###R, where ### is the ordinal value of the last\ncharacter of the left-hand word, or .U+XXXXL and .U+XXXXR for a character\nfrom U+0080 up.  A line that is UTF-8 text is cut by character; any other\nline is cut by byte and written as $HEX[].  $HEX[] input is accepted.\n");
        exit(0);
    }
  }
  argc -= optind;
  argv += optind;
  if (argc < 1) {
    goto usage;
  }
  if (argc > 1) {
    lenflag = atoi(argv[1]);
    if (lenflag > 0 && lenflag < MAXLINE)
      midflag = 0;
    if (argv[1][0] == '+')
      midflag = 1;
  }

  if (strlen(argv[0]) > MAXLINE / 2) {
    fprintf(stderr, "Invalid basename specified: %s\n", argv[0]);
    exit(1);
  }
  strcpy(dbuf, "$HEX[");
#ifdef ICONV
  utf = iconv_open("windows-1252","utf8//IGNORE");
  if (utf == (iconv_t)-1 ) {
    perror("iconv to utf8");
    exit(1);
  }
  cp1252 = iconv_open("utf8","windows-1252//IGNORE");
  if (cp1252 == (iconv_t)-1 ) {
    perror("iconv to windows-1252");
    exit(1);
  }
#endif

  while (fgets(buf, MAXLINE, stdin)) {
    linecnt++;
    len = 0;
    s = buf;
    hexflag = 0;

    while (len < MAXLINE && (c = *s)) {
      if (c == 10 || c == 13) {
        *s = 0;
        break;
      }
      if (c < ' ')
        hexflag |= 1;
      s++;
      len++;
    }
    if (len == 0) continue;


    /* $HEX[...]: decoded when the line ends in ']' and holds an even number
     * of hex digits.  The old test (len > 8, no check of the payload) took
     * $HEX[41] -- one byte -- literally, and decoded $HEX[zz] to nothing.
     * Anything malformed is a literal password; an empty payload is skipped,
     * as an empty line is.  A decoded line is binary only if its bytes are,
     * so $HEX[] of UTF-8 text files exactly as the text itself. */
    if (len >= 6 && strncmp(buf, "$HEX[", 5) == 0 && buf[len - 1] == ']' &&
        ((len - 6) & 1) == 0) {
      for (x = 5; x < len - 1; x++)
        if (trhex[(unsigned char) buf[x]] > 15)
          break;
      if (x == len - 1) {
        if (len == 6)
          continue;
        buf[len - 1] = 0;
        len = get32(buf + 5, buf, (len - 6) / 2);
        if (len <= 0)
          continue;
        hexflag = 0;
        for (x = 0; x < len; x++)
          if ((unsigned char) buf[x] < ' ')
            hexflag = 1;
      }
    }
    /* Text is well-formed UTF-8 with no control byte, and its unit is the
     * character; in anything else each byte is a unit, as before. */
    nunits = 0;
    if (!hexflag) {
      for (x = 0; x < len; ) {
        int n = u8len((unsigned char *) buf + x, len - x, &cp);
        if (n == 0) {
          hexflag = 1;
          break;
        }
        uoff[nunits] = x;
        ukey[nunits++] = (cp < 0x80) ? cp : (UKEY | cp);
        x += n;
      }
    }
    if (hexflag) {
      for (x = 0; x < len; x++) {
        uoff[x] = x;
        ukey[x] = (unsigned char) buf[x];
      }
      nunits = len;
    }
    uoff[nunits] = len;
#ifdef ICONV
  /* Ignore this for now */
  if (hexflag) {
    in = buf; out = obuf; inlen = len; outlen = 40000;
    tlen = iconv(utf,&in,&inlen,&out,&outlen);
    outlen = 40000-outlen;
    if (tlen != -1 && outlen) {
      prhex(obuf,&dbuf[5],outlen*2);
      dbuf[5+outlen*2] = ']';
      dbuf[6+outlen*2] = '\n';
      dbuf[7+outlen*2] = 0;
      fwrite(dbuf,outlen*2+7,1,FO1);
    }

    in = buf; out = obuf; inlen = len; outlen = 40000;
    tlen = iconv(cp1252,&in,&inlen,&out,&outlen);
    outlen = 40000-outlen;
    if (tlen != -1 && outlen) {
      prhex(obuf,&dbuf[5],outlen*2);
      dbuf[5+outlen*2] = ']';
      dbuf[6+outlen*2] = '\n';
      dbuf[7+outlen*2] = 0;
      fwrite(dbuf,outlen*2+7,1,FO2);
    }
  }
#endif
    if (maxlen && nunits > maxlen)
      continue;
    if (midflag) {

      for (curlen = nunits / 2 - abs(lenflag); curlen <= nunits / 2 + abs(lenflag); curlen++) {
        if (curlen < 0 || curlen > nunits)
          continue;
        u = curlen;
        gkey = (u > 0) ? ukey[u - 1] : ukey[0];
        if (ordflag && !ordmatch(gkey, ordchar, ordtext, hexflag))
          continue;
        G = group(gkey);
        tlen = uoff[u];
        if (hexflag) {
          prhex(buf, &dbuf[5], tlen * 2);
          JSLI(PV, G->Lefthex, &dbuf[5]);
          if (PV)
            (*PV)++;
          in = buf + tlen;
          tlen = len - tlen;
          prhex(in, &dbuf[5], tlen * 2);
          JSLI(PV, G->Righthex, &dbuf[5]);
          if (PV)
            (*PV)++;
        } else {
          strncpy(obuf, buf, tlen);
          obuf[tlen] = 0;
          JSLI(PV, G->Left, obuf);
          if (PV)
            (*PV)++;

          strncpy(obuf, buf + tlen, len - tlen);
          tlen = len - tlen;
          obuf[tlen] = 0;
          JSLI(PV, G->Right, obuf);
          if (PV)
            (*PV)++;
        }
      }
    } else {
      u = lenflag;
      if (u > nunits)
        u = nunits;
      gkey = (u > 0) ? ukey[u - 1] : ukey[0];
      if (ordflag && !ordmatch(gkey, ordchar, ordtext, hexflag))
        continue;
      G = group(gkey);
      tlen = uoff[u];
      if (hexflag) {
        prhex(buf, &dbuf[5], tlen * 2);
        JSLI(PV, G->Lefthex, &dbuf[5]);
        if (PV)
          (*PV)++;
        in = buf + tlen;
        tlen = len - tlen;
        if (tlen > 0) {
          prhex(in, &dbuf[5], tlen * 2);
          JSLI(PV, G->Righthex, &dbuf[5]);
          if (PV)
            (*PV)++;
        }
      } else {
        strncpy(obuf, buf, tlen);
        obuf[tlen] = 0;
        JSLI(PV, G->Left, obuf);
        if (PV)
          (*PV)++;

        if (tlen < len) {
          strncpy(obuf, buf + tlen, len - tlen);
          tlen = len - tlen;
          obuf[tlen] = 0;
          JSLI(PV, G->Right, obuf);
          if (PV)
            (*PV)++;
        }
      }
    }
  }
  printf("%ld lines processed\n", linecnt);
  /* The sort array grows as needed.  It was sized by input lines, but one
   * cut character's file can hold up to 2*range+1 parts per line ("aaaa"
   * with -r 2 files five under 'a'), and the sort wrote past the end. */
  linecnt = 0;
  gkey = 0;
  JLF(PV, Groups, gkey);
  while (PV) {
    int cursize, y;
    G = (struct Group *) *PV;

    if (G->Left == NULL && G->Lefthex == NULL) goto nextgroup;
    gname(obuf, argv[0], gkey, "L");
    FO1 = fopen(obuf, "wb");
    if (!FO1) {
      perror(obuf);
      exit(1);
    }
    if (dorule) {
      gname(obuf, argv[0], gkey, "L.rule");
      FO2 = fopen(obuf, "wb");
      if (!FO2) {
        perror(obuf);
        exit(1);
      }
    }
    obuf[0] = 0;
    if (dosort) {
      cursize = 0;
      JSLF(PV, G->Left, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          tsort_room(&tsortcap, cursize);
          Tsort[cursize].count = *PV;
          Tsort[cursize].line = strdup(obuf);
          if (!Tsort[cursize].line) {
            fprintf(stderr, "Out of memory allocating string\n");
            exit(1);
          }
          cursize++;
        }
        JSLN(PV, G->Left, obuf);
      }
      obuf[0] = 0;
      JSLF(PV, G->Lefthex, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          in = obuf;
          out = dbuf + 5;
          tlen = 0;
          while ((*out = *in)) {
            tlen++;
            out++;
            in++;
          }
          *out++ = ']';
          *out++ = '\n', *out++ = 0;
          tsort_room(&tsortcap, cursize);
          Tsort[cursize].count = *PV;
          Tsort[cursize].line = strdup(dbuf);
          if (!Tsort[cursize].line) {
            fprintf(stderr, "Out of memory allocating string\n");
            exit(1);
          }
          cursize++;
        }
        JSLN(PV, G->Lefthex, obuf);
      }
      qsort(Tsort, cursize, sizeof(struct Sort), xsort);
      linecnt += cursize;
      for (y = 0; y < cursize; y++) {
        if (analfreq)
          fprintf(FO1, "%ld ", Tsort[y].count);
        fputs(Tsort[y].line, FO1);
        fputc('\n', FO1);
        if (dorule) {
          int llen, olen;;
          if (strncmp(Tsort[y].line, "$HEX[", 5) == 0)
            binparts++;
          else {
            olen = llen = strlen(Tsort[y].line);
            for (out = buf; olen; olen--) {
              *out++ = '^';
              *out++ = Tsort[y].line[olen - 1];
            }
            *out++ = '\n';
            *out = 0;
            fputs(buf, FO2);
          }
        }
        free(Tsort[y].line);
      }
    } else {
      JSLF(PV, G->Left, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          if (analfreq)
            fprintf(FO1, "%ld ", *PV);
          fputs(obuf, FO1);
          fputc('\n', FO1);
          if (dorule) {
            int llen, olen;;
            olen = llen = strlen(obuf);
            for (out = buf; olen; olen--) {
              *out++ = '^';
              *out++ = obuf[olen - 1];
            }
            *out++ = '\n';
            *out = 0;
            fputs(buf, FO2);
          }
          linecnt++;
        }
        JSLN(PV, G->Left, obuf);
      }
      obuf[0] = 0;
      JSLF(PV, G->Lefthex, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          in = obuf;
          out = dbuf + 5;
          tlen = 0;
          while ((*out = *in)) {
            tlen++;
            out++;
            in++;
          }
          *out++ = ']';
          *out++ = '\n', *out++ = 0;
          if (analfreq) fprintf(FO1, "%ld ", *PV);
          fputs(dbuf, FO1);
          if (dorule)
            binparts++;
          linecnt++;
        }
        JSLN(PV, G->Lefthex, obuf);
      }
    }
    if (ftell(FO1))
      fclose(FO1);
    else {
      fclose(FO1);
      gname(obuf, argv[0], gkey, "L");
      unlink(obuf);
    }
    if (dorule) {
      if (ftell(FO2))
        fclose(FO2);
      else {
        fclose(FO2);
        gname(obuf, argv[0], gkey, "L.rule");
        unlink(obuf);
      }
    }

    gname(obuf, argv[0], gkey, "R");
    FO1 = fopen(obuf, "wb");
    if (!FO1) {
      perror(obuf);
      exit(1);
    }
    if (dorule) {
      gname(obuf, argv[0], gkey, "R.rule");
      FO2 = fopen(obuf, "wb");
      if (!FO2) {
        perror(obuf);
        exit(1);
      }
    }
    obuf[0] = 0;
    if (dosort) {
      cursize = 0;
      JSLF(PV, G->Right, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          tsort_room(&tsortcap, cursize);
          Tsort[cursize].count = *PV;
          Tsort[cursize].line = strdup(obuf);
          if (!Tsort[cursize].line) {
            fprintf(stderr, "Out of memory allocating string\n");
            exit(1);
          }
          cursize++;
        }
        JSLN(PV, G->Right, obuf);
      }
      obuf[0] = 0;
      JSLF(PV, G->Righthex, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          in = obuf;
          out = dbuf + 5;
          tlen = 0;
          while ((*out = *in)) {
            tlen++;
            out++;
            in++;
          }
          *out++ = ']';
          *out++ = '\n', *out++ = 0;
          tsort_room(&tsortcap, cursize);
          Tsort[cursize].count = *PV;
          Tsort[cursize].line = strdup(dbuf);
          if (!Tsort[cursize].line) {
            fprintf(stderr, "Out of memory allocating string\n");
            exit(1);
          }
          cursize++;
        }
        JSLN(PV, G->Righthex, obuf);
      }
      qsort(Tsort, cursize, sizeof(struct Sort), xsort);
      linecnt += cursize;
      for (y = 0; y < cursize; y++) {
        if (analfreq)
          fprintf(FO1, "%ld ", Tsort[y].count);
        fputs(Tsort[y].line, FO1);
        fputc('\n', FO1);
        if (dorule) {
          int llen, olen;;
          if (strncmp(Tsort[y].line, "$HEX[", 5) == 0)
            binparts++;
          else {
            llen = strlen(Tsort[y].line);
            for (out = buf, olen = 0; olen < llen; olen++) {
              *out++ = '$';
              *out++ = Tsort[y].line[olen];
            }
            *out++ = '\n';
            *out = 0;
            fputs(buf, FO2);
          }
        }
        free(Tsort[y].line);
      }
    } else {
      JSLF(PV, G->Right, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          if (analfreq) fprintf(FO1, "%ld ", *PV);
          fputs(obuf, FO1);
          fputc('\n', FO1);
          if (dorule) {
            int llen, olen;;
            llen = strlen(obuf);
            for (out = buf, olen = 0; olen < llen; olen++) {
              *out++ = '$';
              *out++ = obuf[olen];
            }
            *out++ = '\n';
            *out = 0;
            fputs(buf, FO2);
          }
          linecnt++;
        }
        JSLN(PV, G->Right, obuf);
      }
      obuf[0] = 0;
      JSLF(PV, G->Righthex, obuf);
      while (PV) {
        if (keepOccur == 0 || *PV > keepOccur) {
          in = obuf;
          out = dbuf + 5;
          tlen = 0;
          while ((*out = *in)) {
            tlen++;
            out++;
            in++;
          }
          *out++ = ']';
          *out++ = '\n', *out++ = 0;
          if (analfreq) fprintf(FO1, "%ld ", *PV);
          fputs(dbuf, FO1);
          if (dorule)
            binparts++;
          linecnt++;
        }
        JSLN(PV, G->Righthex, obuf);
      }
    }
    if (ftell(FO1))
      fclose(FO1);
    else {
      fclose(FO1);
      gname(obuf, argv[0], gkey, "R");
      unlink(obuf);
    }
    if (dorule) {
      if (ftell(FO2))
        fclose(FO2);
      else {
        fclose(FO2);
        gname(obuf, argv[0], gkey, "R.rule");
        unlink(obuf);
      }
    }
    JSLFA(rc, G->Left);
    memsum += rc;
    JSLFA(rc, G->Lefthex);
    memsum += rc;
    JSLFA(rc, G->Right);
    memsum += rc;
    JSLFA(rc, G->Righthex);
    memsum += rc;
  nextgroup:
    JLN(PV, Groups, gkey);
  }
  if (binparts)
    fprintf(stderr, "%lu binary parts not written as rules\n", (unsigned long) binparts);
  printf("%lu lines written\n", linecnt);
  printf("%lu total memory used\n", memsum);

  return (0);
}

