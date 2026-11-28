/* execve.c: an execve() for geriatric unices without #! */

/*
   NOTE: this file depends on a hack in footobar.c which places two free
   spots before av[][] so that execve does not have to call malloc.
*/

#define giveupif(x) { if (x) goto fail; }

extern int rc_execve(char *path, char **av, char **ev) {
#ifdef __human68k__
/*--------------------------------------------------
	  Human68K 向け：一度コマンドライン文字列に戻して system() で一発起動
	  （もし _dos_exec 等の具体的な関数名が分かれば後ほど最適化します）
	--------------------------------------------------*/
	int status;
	char cmdline[1024] = {0};

	/* 
	   av[][] に入っている引数をスペース区切りで1つの文字列に組み立て直します
	   例: av = {"ls.x", "-l", NULL} -> cmdline = "ls.x -l"
	*/
	int i = 0;
	while (av[i] != NULL) {
		if (i > 0) strcat(cmdline, " ");
		strcat(cmdline, av[i]);
		i++;
	}
	/* 
	   C標準ライブラリの system() を呼び出します。
	   通常、Human68K環境向けのツールチェーンであれば、system() は
	   内部で適切に Human68K の DOSコール(_EXEC) を叩くように実装されています。
	*/
	status = system(cmdline);
	
	if (status < 0) {
		return -1; /* 起動失敗 */
	}

	setstatus(-1, status); /* 終了コードをシェルに反映 */
	rc_raise(eError);      /* シェルのメインループ（トップレベル）へ安全にジャンプ */
	return -1;
#else
	int fd, len, fst, snd, end;
	bool noarg;
	char pb[256]; /* arbitrary but generous limit */
	execve(path, av, ev);
	if (errno != ENOEXEC)
		return -1;
	fd = rc_open(path, rFrom);
	giveupif(fd < 0);
	len = read(fd, pb, sizeof pb);
	rc_close(fd);
	/* reject scripts which don't begin with #! */
	giveupif(len <= 0 || pb[0] != '#' || pb[1] != '!');
	for (fst = 2; fst < len && (pb[fst] == ' ' || pb[fst] == '\t'); fst++)
		; /* skip leading whitespace */
	giveupif(fst == len);
	for (snd = fst; snd < len && pb[snd] != ' ' && pb[snd] != '\t' && pb[snd] != '\n'; snd++)
		; /* skip first arg */
	giveupif(snd == len);
	noarg = (pb[snd] == '\n');
	pb[snd++] = '\0'; /* null terminate the first arg */
	if (!noarg) {
		while (snd < len && (pb[snd] == ' ' || pb[snd] == '\t'))
			snd++; /* skip whitespace to second arg */
		giveupif(snd == len);
		noarg = (pb[snd] == '\n'); /* could have trailing whitespace after only one arg */
		if (!noarg) {
			for (end = snd; end < len && pb[end] != ' ' && pb[end] != '\t' && pb[end] != '\n'; end++)
				; /* skip to the end of the second arg */
			giveupif(end == len);
			if (pb[end] == '\n') {
				pb[end] = '\0'; /* null terminate the first arg */
			} else {		/* else check for a spurious third arg */
				pb[end++] = '\0';
				while (end < len && (pb[end] == ' ' || pb[end] == '\t'))
					end++;
				giveupif(end == len || pb[end] != '\n');
			}
		}
	}
	*av = path;
	if (!noarg)
		*--av = pb + snd;
	*--av = pb + fst;
	execve(*av, av, ev);
	return -1;
fail:	errno = ENOEXEC;
	return -1;
#endif
}
