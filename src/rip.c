/*
 * File for the fun ends, death or a total win
 *
 * @(#)rip.c	3.20 (Bell Labs) 2/17/82
 */

#ifdef BSD4_2
#include <sys/time.h>
#else
#include <time.h>
#endif
#include <signal.h>
#include <ctype.h>
#include <sys/types.h>
#include <pwd.h>
#include <fcntl.h>
#include <sys/resource.h>
#include "mach_dep.h"
#include "rogue.h"
#include "rogue.ext"

static char *rip[] = {
"                       __________",
"                      /          \\",
"                     /    REST    \\",
"                    /      IN      \\",
"                   /     PEACE      \\",
"                  /                  \\",
"                  |                  |",
"                  |                  |",
"                  |   killed by a    |",
"                  |                  |",
"                  |       1982       |",
"                 *|     *  *  *      | *",
"         ________)/\\\\_//(\\/(/\\)/\\//\\/|_)_______",
};
#define RIP_LINES (sizeof rip / (sizeof (char *)))

char	*killname();

/*
 * death:
 *	Do something really fun when he dies
 */

death(monst)
reg char monst;
{
    reg char dp, *killer;
    reg struct tm *lt;
    time_t date;
    char buf[LINLEN];
    struct tm *localtime();

    time(&date);
    lt = localtime(&date);
    clear();
    move(8, 0);
    for (dp = 0; dp < RIP_LINES; dp++)
	printw("%s\n", rip[dp]);
    mvaddstr(14,28 - ((strlen(whoami) + 1) / 2),whoami);
    purse -= purse/10;
    sprintf(buf, "%d Au", purse);
    mvaddstr(15, 28 - ((strlen(buf) + 1) / 2), buf);
    killer = killname(monst);
    mvaddstr(17, 28 - ((strlen(killer) + 1) / 2), killer);
    mvaddstr(16, 33, vowelstr(killer));
    sprintf(prbuf, "%4d", 1900 + lt->tm_year);
    mvaddstr(18, 26, prbuf);
    move(LINES-1, 0);
    draw(stdscr);
    score(purse, 0, monst);
    endwin();
    byebye(0);
}

/*
 * go_on:
 *	Wait for the player under the last screens of the game: the
 *	tombstone or the quit and then the pack, and, if leave is set,
 *	for return once more.  Says whether the names or the edit were
 *	asked for.
 */
static
go_on(aflag, leave)
int aflag;
bool leave;
{
    struct object *obj;
    struct linked_list *item;
    char *packend, ch;

    if(aflag == 0 || aflag == 1) {
	if(aflag) packend = "when you chickened out";
	     else packend = "at your untimely demise";
	printf("[Hit return to continue]");
	fflush(stdout);
	getnstr(prbuf, LINLEN - 1);
	wclear(hw);
	wprintw(hw,"Contents of your pack %s:\n\n",packend);
	idenpack();		/* identify all the pack */
	scrollok(hw, TRUE);
	for(ch='a', item = pack; item != NULL; item = next(item), ch++) {
		obj = OBJPTR(item);
		wprintw(hw,"%c) %s\n",ch,inv_name(obj,FALSE));
	}
	wprintw(hw,"---   %d gold pieces   ---\n",purse);
	draw(hw);
    }
    if (aflag == -1)
	return 0;
    endwin();
    if (!leave)
	return 0;
    mvwaddstr(hw,LINES-1,0,"[Press return to continue]");
    draw(hw);
    fflush(stdout);
    wgetnstr(hw, prbuf, LINLEN - 1);
    wclear(cw);
    draw(cw);
    endwin();		/* the list is printed with stdio */
    if (author() || wizard)
	if (strcmp(prbuf, "names") == 0)
	    return 1;
	else if (strcmp(prbuf, "edit") == 0)
	    return 2;
    return 0;
}

/*
 * score -- figure score and post it.
 */

/* VARARGS2 */
score(amount, aflag, monst)
char monst;
int amount, aflag;
{
    static struct sc_ent {
	int sc_score;		/* gold */
	char sc_name[LINLEN];	/* players name */
	int sc_flags;		/* reason for being here */
	int sc_level;		/* dungeon level */
	int sc_uid;		/* user ID */
	char sc_monster;	/* killer */
	int sc_explvl;		/* experience level */
	long int sc_exppts;	/* experience points */
	char sc_date[30];	/* time this score was posted */
    } top_ten[10];
    reg struct sc_ent *scp;
    reg int i, fd, prflags = 0;
    reg struct sc_ent *sc2;
    reg FILE *outf;
    reg char *killer;
    static char *reason[] = {"Killed","Chickened out","A total winner"};

    bool keep, locked = TRUE, edit = FALSE, small;
    char *why = "was kept locked";
    struct rlimit lim;
    sigset_t set, oset, emask;
    void (*oquit)();

    if (!rg_result(amount, aflag, monst))
	mvaddstr(LINES - 2, 0, "Sorry, no record of this game could be written.");
    signal(SIGHUP, SIG_IGN);
    signal(SIGINT, byebye);
    /*
     * Open file and read list
     */

    if ((fd = scorefd) < 0) {
	go_on(aflag, FALSE);
	return;
    }
    lseek(fd, 0L, 0);
    if ((outf = fdopen(fd, "w")) == NULL) {
	close(fd);
	go_on(aflag, FALSE);
	return;
    }

    for (scp = top_ten; scp < &top_ten[10]; scp++) {
	scp->sc_score = 0;
	for (i = 0; i < 80; i++)
	    scp->sc_name[i] = rnd(255);
	scp->sc_flags = rand();
	scp->sc_level = rand();
	scp->sc_monster = rand();
	scp->sc_uid = rand();
	scp->sc_date[0] = NULL;
    }

    /*
     * The table is written back for a game the wizard has not played,
     * and again once the author or the wizard has edited it, unless
     * only part of it could be written
     */
    small = getrlimit(RLIMIT_FSIZE, &lim) == 0 && lim.rlim_cur < sizeof top_ten;
    keep = !waswizard && aflag != -1 && !small;
    if (aflag != -1) {		/* nothing ends it before it is kept */
	signal(SIGINT, SIG_IGN);
	oquit = signal(SIGQUIT, SIG_IGN);
	sigemptyset(&set);
	sigaddset(&set, SIGHUP);
	sigaddset(&set, SIGTERM);
	sigprocmask(SIG_BLOCK, &set, &emask);
    }
again:
    if (keep)
	locked = hold_sc(fd);
    lseek(fd, 0L, 0);
    i = encread((char *) top_ten, sizeof top_ten, fd);
    if (i < 0 && locked) {	/* a table not read is not written */
	locked = FALSE;
	why = "could not be read";
    }
    /*
     * Keep the entries read whole that hold a score and one of the
     * three flags, in the order they come, and take the rest for empty
     */
    for (scp = sc2 = top_ten; scp < &top_ten[10]; scp++)
	if ((char *) (scp + 1) - (char *) top_ten <= i && scp->sc_score != 0
	  && scp->sc_flags >= 0 && scp->sc_flags <= 2)
	    *sc2++ = *scp;
    while (sc2 < &top_ten[10])
	sc2++->sc_score = 0;
    /*
     * Insert her in list if need be
     */
    if (!waswizard && locked && !edit) {
	for (scp = top_ten; scp < &top_ten[10]; scp++)
	    if (amount > scp->sc_score)
		break;
	if (scp < &top_ten[10]) {
	    for (sc2 = &top_ten[9]; sc2 > scp; sc2--)
		*sc2 = *(sc2-1);
	    scp->sc_score = amount;
	    strcpy(scp->sc_name, whoami);
	    scp->sc_flags = aflag;
	    if (aflag == 2)
		scp->sc_level = max_level;
	    else
		scp->sc_level = level;
	    scp->sc_monster = monst;
	    scp->sc_uid = getuid();
	    scp->sc_explvl = pstats.s_lvl;
	    scp->sc_exppts = pstats.s_exp;
	    strcpy(scp->sc_date,gettime());
	}
    }
    if (!edit) {
	/*
	 * Update the list file, with every signal held back meanwhile,
	 * and let go of it before waiting for the player
	 */
	sigfillset(&set);
	sigprocmask(SIG_BLOCK, &set, &oset);
	if (keep && locked) {
	    fseek(outf, 0L, 0);
	    encwrite((char *) top_ten, sizeof top_ten, outf);
	    fflush(outf);
	}
	rel_sc(fd);
	signal(SIGTERM, byebye);
	if (aflag != -1) {
	    signal(SIGINT, byebye);
	    signal(SIGQUIT, oquit);
	}
	sigprocmask(SIG_SETMASK, aflag != -1 ? &emask : &oset,
	    (sigset_t *) NULL);
	prflags = go_on(aflag, TRUE);	/* the table is written: wait now */
	if (prflags == 2 && locked) {
	    /*
	     * The list is to be edited: take it again, and keep it
	     * locked until it is written back
	     */
	    edit = TRUE;
	    keep = !small;
	    goto again;
	}
    }
    if (!locked)
	printf("\nThe score file %s, and %s.\n", why,
	    waswizard || aflag == -1 || edit ? "is left as it is"
	      : "this score is not in it");
    /*
     * Print the list.  It goes out through stdio, not curses, so a stop
     * here is the shell's: curses' would draw the game's screen again
     * when the game is continued.
     */
#ifdef SIGTSTP
    signal(SIGTSTP, SIG_DFL);
#endif
    printf("\nTop Ten Adventurers:\nRank\tScore\tName\n");
    for (scp = top_ten; scp < &top_ten[10]; scp++) {
	if (scp->sc_score && scp->sc_flags >= 0 && scp->sc_flags <= 2) {
	    printf("%d\t%d\t",(int) (scp - top_ten) + 1,scp->sc_score);
	    prsafe(scp->sc_name, sizeof scp->sc_name);
	    printf(": ");
	    prsafe(scp->sc_date, sizeof scp->sc_date);
	    printf("\t\t--> %s on level %d",
		reason[scp->sc_flags],scp->sc_level);
	    if (scp->sc_flags == 0) {
		printf(" by a");
		killer = killname(scp->sc_monster);
		if (*killer == 'a' || *killer == 'e' || *killer == 'i' ||
		    *killer == 'o' || *killer == 'u')
			putchar('n');
		printf(" %s", killer);
	    }
	    printf(" [Exp: %d/%ld]",scp->sc_explvl,scp->sc_exppts);
	    if (prflags == 1) {
		struct passwd *pp, *getpwuid();

		if ((pp = getpwuid(scp->sc_uid)) == NULL)
		    printf(" (%d)", scp->sc_uid);
		else
		    printf(" (%s)", pp->pw_name);
		putchar('\n');
	    }
	    else if (prflags == 2) {
		fflush(stdout);
		wgetnstr(cw, prbuf, LINLEN - 1);
		if (prbuf[0] == 'd') {
		    for (sc2 = scp; sc2 < &top_ten[9]; sc2++)
			*sc2 = *(sc2 + 1);
		    top_ten[9].sc_score = 0;
		    for (i = 0; i < 80; i++)
			top_ten[9].sc_name[i] = rnd(255);
		    top_ten[9].sc_flags = rand();
		    top_ten[9].sc_level = rand();
		    top_ten[9].sc_monster = rand();
		    top_ten[9].sc_date[0] = NULL;
		    scp--;
		}
	    }
	    else
		printf("\n");
	}
    }
    /*
     * Update the list file once it has been edited, with every signal
     * held back until the whole table is written
     */
    if (keep && locked && prflags == 2) {
	sigfillset(&set);
	sigprocmask(SIG_BLOCK, &set, &oset);
	fseek(outf, 0L, 0);
	encwrite((char *) top_ten, sizeof top_ten, outf);
	fflush(outf);
	sigprocmask(SIG_SETMASK, &oset, (sigset_t *) NULL);
    }
    fclose(outf);
}

/*
 * prsafe:
 *	Print a string from the score file, which ends where its room
 *	does if not before, with a ? for whatever is not a printable
 *	character or a newline, which ends each date.
 */
prsafe(s, n)
reg char *s;
reg int n;
{
    for (; n > 0 && *s != '\0'; n--, s++)
	putchar(*s != '\n' && (*s < ' ' || *s > '~') ? '?' : *s);
}

/*
 * hold_sc:
 *	Lock the score file.  The lock goes when the file is closed.
 *	Return TRUE if the file could be locked.
 */
hold_sc(fd)
int fd;
{
    reg int cnt;
    struct flock fl;

    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0;
    for (cnt = 0; fcntl(fd, F_SETLK, &fl) < 0; cnt++) {
	if (cnt == 10)
	    return FALSE;
	sleep(1);
    }
    return TRUE;
}

/*
 * rel_sc:
 *	Let go of the lock on the score file.
 */
rel_sc(fd)
int fd;
{
    struct flock fl;

    fl.l_type = F_UNLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0;
    fcntl(fd, F_SETLK, &fl);
}

/*
 * endwait:
 *	A hangup, a terminate or a quit under the winner's screens
 *	ends the wait there
 */
int endsig;

static
endwait(sig)
int sig;
{
    endsig = sig;
}

total_winner()
{
    reg struct linked_list *item;
    reg struct object *obj;
    reg int worth, oldpurse, wh, cnt;
    reg char c;
    struct sigaction sa;

    clear();
    addstr("                                                               \n");
    addstr("  @   @               @   @           @          @@@  @     @  \n");
    addstr("  @   @               @@ @@           @           @   @     @  \n");
    addstr("  @   @  @@@  @   @   @ @ @  @@@   @@@@  @@@      @  @@@    @  \n");
    addstr("   @@@@ @   @ @   @   @   @     @ @   @ @   @     @   @     @  \n");
    addstr("      @ @   @ @   @   @   @  @@@@ @   @ @@@@@     @   @     @  \n");
    addstr("  @   @ @   @ @  @@   @   @ @   @ @   @ @         @   @  @     \n");
    addstr("   @@@   @@@   @@ @   @   @  @@@@  @@@@  @@@     @@@   @@   @  \n");
    addstr("                                                               \n");
    addstr("     Congratulations, you have made it to the light of day!    \n");
    addstr("\nYou have joined the elite ranks of those who have escaped the\n");
    addstr("Dungeons of Doom alive.  You journey home and sell all your loot at\n");
    addstr("a great profit and are admitted to the fighters guild.\n");
    mvaddstr(LINES - 1, 0,spacemsg);
    refresh();
    sa.sa_handler = endwait;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGHUP, &sa, (struct sigaction *) NULL);
    sigaction(SIGTERM, &sa, (struct sigaction *) NULL);
    sigaction(SIGQUIT, &sa, (struct sigaction *) NULL);
    rg_space();
    clear();
    mvaddstr(0, 0, "   Worth  Item");
    oldpurse = purse;
    cnt = 1;
    idenpack();
    for (item = pack; item != NULL; item = next(item)) {
	obj = OBJPTR(item);
	worth = get_worth(obj);
	worth *= obj->o_count;
	mvprintw(cnt, 0, "  %5d  %s",worth,inv_name(obj,FALSE));
	purse += worth;
	if (++cnt >= LINES - 2) {
	    cnt = 1;
	    mvaddstr(LINES - 1, 0, morestr);
	    refresh();
	    if (endsig == 0)
		rg_space();
	    clear();
	}
    }
    mvprintw(cnt + 1,0,"---  %5d  Gold Pieces  ---",oldpurse);
    refresh();
    if (endsig != 0) {		/* no one is there to press return */
	close(0);
	open("/dev/null", O_RDONLY);
    }
    score(purse, 2, 0);
    byebye(0);
}

char *
killname(monst)
reg char monst;
{
    if (isalpha(monst))
	return monsters[mon_index(monst)].m_name;
    else		/* things other than monsters */
	switch (monst) {
	    case 1:	return "arrow";
	    case 2:	return "dart";
	    case 3:	return "bolt";
	    case 4:	return "magic pool";
	    case 5:	return "exploding rod";
	    case 6:	return "burning scroll";
	}
    return "";
}
