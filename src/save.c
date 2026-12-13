/*
 * save and restore routines
 *
 * @(#)save.c	7.0	(Bell Labs)	10/08/82
 */

#include <ctype.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>
#include <fcntl.h>
#include "rogue.h"
#include "rogue.ext"

EXTCHAR version[], encstr[], *strerror();
EXTCHAR *ctime();
#include <errno.h>

typedef struct stat STAT;
STAT sbuf;

/*
 * save_it:
 *	Ask where to save the current game, and save it
 */
save_it()
{
	reg FILE *savef;
	reg int c, fd;
	char buf[LINLEN];

	mpos = 0;
	if (file_name[0] != NULL) {
	    msg("Save file (%s)? ", file_name);
	    do {
		c = lower(readchar());
		if(c == ESCAPE) {
		    msg("");
		    return FALSE;
		}
	    } while (c != 'n' && c != 'y');
	    mpos = 0;
	    if (c == 'y')
		goto gotfile;
	}
	msg("File name: ");
	mpos = 0;
	buf[0] = NULL;
	if(get_str(buf, cw) == QUIT) {
	    msg("");
	    return FALSE;
	}
	if (buf[0] == '~' && strlen(home) + strlen(buf) < LINLEN) {
	    strcpy(prbuf, buf[1] == '/' ? buf + 2 : buf + 1);
	    strcpy(buf, home);		/* a file in the home directory */
	    strcat(buf, prbuf);
	}
	strcpy(file_name, buf);
gotfile:
	setuid(getuid());	/* restore id for writing file */
	setgid(getgid());
	umask(022);
	/*
	 * Nobody but the player may read or write the file, from the
	 * moment it is there.  A regular file in the way is removed;
	 * anything else under the name, a link among them, is neither
	 * written to nor written through.
	 */
	if (stat(file_name, &sbuf) >= 0 && (sbuf.st_mode & S_IFMT) == S_IFREG)
	    unlink(file_name);
	if ((fd = open(file_name, O_WRONLY|O_CREAT|O_EXCL, 0400)) < 0) {
	    msg(strerror(errno));
	    return FALSE;
	}
	if ((savef = fdopen(fd, "w")) == NULL) {
	    msg(strerror(errno));
	    close(fd);
	    unlink(file_name);
	    return FALSE;
	}
	/*
	 * write out encrpyted file (after a stat). The fwrite
	 * is to force allocation of the buffer before the write.
	 */
	if (save_file(savef))
	    return TRUE;
	unlink(file_name);
	msg("Could not save game to file %s", file_name);
	return FALSE;
}

/*
 * auto_save:
 *	End the game on a signal.  Only an S saves the game.
 */
auto_save()
{
	reg FILE *savef;
	reg int i;

	for (i = 0; i < NSIG; i++)
		signal(i, SIG_IGN);
	if (rg_playing())	/* a file being played back is cut short */
		rg_refuse("Sorry, saved game was not played back.");
	file_name[0] = NULL;	/* only an S saves the game */
	setuid(getuid());
	setgid(getgid());
	umask(022);
	if (file_name[0] != NULL)
	    if ((savef = fopen(file_name,"w")) != NULL)
		save_file(savef);
	byebye(1);
}

/*
 * save_file:
 *	Write the saved game on the file
 */
save_file(savef)
reg FILE *savef;
{
	reg int ok;
	void (*xfsz)();

#ifdef notdef
	wclear(hw);
	draw(hw);
	fstat(fileno(savef), &sbuf);
	fwrite("junk", 1, 5, savef);
	fseek(savef, 0L, 0);
#ifdef notdef
	_endwin = TRUE;
#endif
	encwrite(version,(unsigned int)(sbrk(0) - version), savef);
	fclose(savef);
#else
	/*
	 * A file grown past the limit on its size is a write that fails,
	 * not the end of the game
	 */
	xfsz = signal(SIGXFSZ, SIG_IGN);
	ok = rg_save(savef);
	if (fclose(savef) != 0)
	    ok = FALSE;
	signal(SIGXFSZ, xfsz);
	if (ok) {
	    wclear(hw);
	    draw(hw);
	}
	return ok;
#endif
}

/*
 * restore:
 *	Restore a saved game from a file
 */
restore(file, envp)
reg char *file;
char **envp;
{
	reg int inf, pid;
	int ret_status;
	extern char **environ;
	char buf[LINLEN];
	STAT sbuf2;

	if ((inf = open(file, O_RDONLY|O_NONBLOCK)) < 0
	  || fstat(inf, &sbuf2) < 0) {
	    printf("Cannot read save game %s\n",file);
	    return FALSE;
	}
	fflush(stdout);
	if (encread(buf, strlen(version) + 1, inf) != strlen(version) + 1
	  || strcmp(buf, version) != 0) {
	    printf("Sorry, saved game is out of date.\n");
	    return FALSE;
	}

	fflush(stdout);
	lseek(inf, 0L, 0);
	if (!rg_load(inf, (long) sbuf2.st_size))
		return FALSE;
#ifdef notdef
	brk(version + sbuf2.st_size);
	if (wizard)	/* don't do checks if '-w' flag was specified */
		encread(version, (unsigned int) sbuf2.st_size, inf);
	else {
		encread(version, (unsigned int) sbuf2.st_size, inf);
		if (!wizard) {
		    if(sbuf2.st_ino!=sbuf.st_ino) {
			printf("Sorry, saved game is not in the same file.\n");
			return FALSE;
		    }
		    else if (sbuf2.st_ctime - sbuf.st_ctime > 30) {
			printf("Sorry, file has been touched.\n");
			return FALSE;
		    }
		}
	}
	/*
	 * we do not close the file so that we will have a hold of the
	 * inode for as long as possible
	 */
	mpos = 0;
	mvwprintw(cw, 0, 0, "%s: %s", file, ctime(&sbuf2.st_mtime));
#endif
	/*
	 * defeat multiple restarting from the same place
	 */
	if (!wizard && !rg_checking()) {
	    if (sbuf2.st_nlink != 1 || (lstat(file, &sbuf) >= 0
	      && (sbuf.st_mode & S_IFMT) == S_IFLNK)) {
		printf("Cannot restore from a linked file\n");
		return FALSE;
	    }
#ifdef notdef
	    else {
		while((pid = fork()) < 0)
			sleep(1);
		if(pid == 0) {		/* set id to unlink file */
		    setuid(getuid());
		    setgid(getgid());
		    exit(unlink(file));
		}
		else {			/* wait for unlink to finish */
		    while(wait(&ret_status) != pid)
			continue;
		    if (ret_status < 0) {
			printf("Cannot unlink file\n");
			return FALSE;
		    }
		}
	    }
#endif
	}
	environ = envp;
#ifdef notdef
	if (!My_term && isatty(2)) {
	    reg char	*sp;

	    _tty_ch = 2;
	    gettmode();
	    if ((sp = getenv("TERM")) == NULL)
		sp = Def_term;
	    setterm(sp);
	}
	else
	    setterm(Def_term);
#endif
	if (strlen(file) < LINLEN)
		strcpy(file_name, file);
#ifdef notdef
	setup();
	clearok(curscr, TRUE);
	touchwin(cw);
	srand(getpid());
	playit();
#endif
	return rg_play(file, inf, sbuf2.st_mtime);
}

/*
 * perform an encrypted write
 */
encwrite(start, size, outf)
reg char *start;
unsigned int size;
reg FILE *outf;
{
	reg char *ep;

	ep = encstr;

	while (size--)
	{
		putc(*start++ ^ *ep++, outf);
		if (*ep == '\0')
			ep = encstr;
	}
}


/*
 * perform an encrypted read
 */
encread(start, size, inf)
reg char *start;
unsigned int size;
reg int inf;
{
	reg char *ep, *buff;
	reg int rdsiz;
	reg unsigned int siz;

	buff = start;
	for (siz = size; siz > 0;) {
	    rdsiz = read(inf,buff,(siz > 16384 ? 16384 : siz));
	    if (rdsiz == -1)
		return rdsiz;
	    if (rdsiz == 0)		/* the file ends early */
		break;
	    siz -= rdsiz;
	    buff += rdsiz;
	}

	ep = encstr;
	size -= siz;
	siz = size;
	while (siz--) {
	    *start++ ^= *ep++;
	    if (*ep == NULL)
		ep = encstr;
	}
	return size;
}
