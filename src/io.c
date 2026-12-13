/*
 * Various input/output functions
 *
 * @(#)io.c	7.0	(Bell Labs)	10/08/82
 */

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include "rogue.h"
#include "mach_dep.h"
#include "rogue.ext"

/*
 * msg:
 *	Display a message at the top of the screen.
 */

static char msgbuf[BUFSIZ];
static int newpos = 0;


/*VARARGS1*/
msg(char *fmt, ...)
{
    va_list ap;

    /*
     * if the string is "", just clear the line
     */
    if (*fmt == '\0')
    {
	wmove(cw, 0, 0);
	wclrtoeol(cw);
	mpos = 0;
	return;
    }
    /*
     * otherwise add to the message and flush it out
     */
    va_start(ap, fmt);
    doadd(fmt, ap);
    va_end(ap);
    endmsg();
}

/*
 * add things to the current message
 */
addmsg(char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    doadd(fmt, ap);
    va_end(ap);
}

/*
 * Display a new msg (giving him a chance to see the previous one if it
 * is up there with the --More--)
 */
endmsg()
{
    register char *sp, *cp;
    register int mlen = strlen(morestr);
    char buf[BUFSIZ];

    cp = buf;
    for (sp = msgbuf; *sp != '\0' && cp < &buf[BUFSIZ - 8]; sp++)
	if (*sp == '\t')
	    do
		*cp++ = ' ';
	    while ((cp - buf) % 8 != 0);
	else if (*sp < ' ' || *sp > '~')
	    *cp++ = '?';
	else
	    *cp++ = *sp;
    *cp = '\0';
    strcpy(msgbuf, buf);
    newpos = strlen(msgbuf);
    strcpy(huh, msgbuf);
    if (mpos)
    {
	mvwaddstr(cw, 0, mpos > COLS - mlen ? COLS - mlen : mpos, morestr);
	draw(cw);
	wait_for(' ');
    }
    if (newpos > COLS - 1)
	msgbuf[newpos = COLS - 1] = '\0';
    mvwaddstr(cw, 0, 0, msgbuf);
    wclrtoeol(cw);
    draw(cw);
    mpos = newpos;
    newpos = 0;
}

doadd(fmt, args)
char *fmt;
va_list args;
{
    /*
     * Do the printf into buf
     */
    vsprintf(&msgbuf[newpos], fmt, args);
    newpos = strlen(msgbuf);
}

/*
 * step_ok:
 *	Returns TRUE if it is ok to step on ch
 */

step_ok(ch)
char ch;
{
	if (dead_end(ch))
		return FALSE;
	else
		return (!isalpha(ch));
}


/*
 * dead_end:
 *	Returns TRUE if you cant walk through that character
 */
dead_end(ch)
char ch;
{
	if (ch == '-' || ch == '|' || ch == ' ' || ch == SECRETDOOR)
		return TRUE;
	else
		return FALSE;
}


/*
 * readchar:
 *	flushes stdout so that screen is up to date and then returns
 *	getchar.
 */

readchar()
{
    char c;
    reg int cnt = 0;

    if (rg_replay(&c))
	return c;
    fflush(stdout);
    for (errno = 0; read(0, &c, 1) <= 0; errno = 0)
	if (errno == EINTR)
	    continue;
	else if (cnt++ > 100)	/* if we are getting infinite EOFs */
	    auto_save();	/* end the game */
	else if (errno == EAGAIN)
	    fcntl(0, F_SETFL, fcntl(0, F_GETFL, 0) & ~O_NONBLOCK);
    rg_key(c);
    return c;
}

/*
 * status:
 *	Display the important stats line.  Keep the cursor where it was.
 */

status(fromfuse)
int fromfuse;
{
    register int oy, ox, room;
    register char *pb;
    static char buf[LINLEN];

    /*
     * If nothing has changed since the last status, don't
     * bother.
     */
    if (nochange)
	return;

    nochange = TRUE;	/* assume no change until something changes it */
    getyx(cw, oy, ox);
    snprintf(buf, sizeof buf, "Level: %d  Gold: %-5d  Hp: %d(%d)  Str: %-2d",
	level, purse, pstats.s_hpt, max_hp, pstats.s_ef.a_str);
    pb = &buf[strlen(buf)];
    snprintf(pb, sizeof buf - (pb - buf), "  Ac: %-2d  Exp: %d/%ld",
	cur_armor != NULL ? cur_armor->o_ac : pstats.s_arm, pstats.s_lvl,
	pstats.s_exp);
    /*
     * Show no more than fits, and leave the last column, the corner
     * of the screen, alone
     */
    room = COLS - 1 - strlen(buf);
    if (room < 0)
	room = 0;
    mvwaddnstr(cw, LINES - 1, 0, buf, COLS - 1);
    switch (hungry_state) {
	case F_HUNGRY:
	    waddnstr(cw, "  Hungry", room);
	when F_WEAK:
	    waddnstr(cw, "  Weak", room);
	when F_FAINT:
	    waddnstr(cw, "  Fainting", room);
    }
    wclrtoeol(cw);
    wmove(cw, oy, ox);
}

/*
 * illeg_ch:
 * 	Returns TRUE if a char shouldn't show on the screen
 */
illeg_ch(ch)
char ch;
{
	if (ch < 32 || ch > 127)
	    return TRUE;
	if (ch >= '0' && ch <= '9')
	    return TRUE;
	return FALSE;
}

/*
 * wait_for
 *	Sit around until the guy types the right key
 */

wait_for(ch)
register char ch;
{
    register char c;

    if (ch == '\n')
        while ((c = readchar()) != '\n' && c != '\r')
	    continue;
    else
        while (readchar() != ch)
	    continue;
}

#include <pwd.h>

/*
 * This routine reports the info from a debug call
 */
debug(errstr)
char *errstr;
{
	register FILE *dfp;
	char *timeptr, *gettime();
	struct passwd *pp, *getpwuid();

	if((dfp = fopen(BUGFILE,"a")) != NULL) { /* save in bug file */
		timeptr = gettime();		/* get time string */
		pp = getpwuid(getuid());	/* get password entry */
		fprintf(dfp,"%s: %s: %s",pp->pw_name,errstr,timeptr);
		fclose(dfp);
	}
	if(wizard || author()) {
		msg(errstr);		/* print message if wizard */
	}
}

/*
 * gettime:
 *	This routine returns the current time as a string
 */
#ifdef BSD4_2
#include <sys/time.h>
#else
#include <time.h>
#endif
char *
gettime()
{
	register char *timeptr;
	char *ctime();
	time_t now;

	time(&now);		/* get current time */
	timeptr = ctime(&now);	/* convert to string */
	return timeptr;		/* return the string */
}


/*
 * prhwfile:
 *	This prints out files for the wizard
 */
prhwfile(fname)
char *fname;
{
	register FILE *tfp;
	register char c;
	register int linecount;

	if(!author())		/* only for the authors eyes */
		return;
	if((tfp = fopen(fname,"r")) == NULL) {
		msg("File not readable");
		return;		/* go if file not readable */
	}
	wclear(hw);
	linecount = 0;
	while((c = fgetc(tfp)) != EOF) {
		waddch(hw,c);
		if(c == '\n')
			++linecount;
		if(linecount >= LINES - 2) {
			dbotline(hw,morestr);
			linecount = 0;
			wclear(hw);
		}
	}
	dbotline(hw,spacemsg);
	restscr(cw);			/* redraw level */
	return;
}


/*
 * dbotline:
 *	Displays message on bottom line and waits for a space to return
 */
dbotline(scr,message)
WINDOW *scr;
char *message;
{
	mvwaddstr(scr,LINES-1,0,message);
	draw(scr);
	wait_for(' ');	
}


/*
 * restscr:
 *	Restores the screen to the terminal
 */
restscr(scr)
WINDOW *scr;
{
	clearok(scr,TRUE);
	touchwin(scr);
}
