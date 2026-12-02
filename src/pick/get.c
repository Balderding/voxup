/* pick/get.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- getting a model: its missing files from their links.
   Each file goes to NAME.part first (a stopped one goes on from where it stopped, by an HTTP range), is checked against
   models.txt's size, and only then gets its real name, so ComfyUI never sees half a file. */
static void dl_say(const char *fmt, ...) {
    va_list a; char b[300]; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    EnterCriticalSection(&S.cs); strcpy(S.dl_msg, b); LeaveCriticalSection(&S.cs);
    vlog(VLOG_INFO, "get", "%s", b);
    if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0);
}
static double gb(long long n) { return (double)n / 1e9; }
static void ini_set(const char *key, const char *val);
/* the licences clicked through (voxup.ini licence_ok = ID,ID,...): Get never downloads a model before that */
static char LIC_OK[2048];
static void lic_key(int m, char *k, size_t kn) {      /* ID, or ID:N once a licence got stricter (licence_rev N) */
    if (S.m[m].licrev > 1) snprintf(k, kn, "%s:%d", S.m[m].id, S.m[m].licrev); else snprintf(k, kn, "%s", S.m[m].id);
}
static int lic_ok(int m) {
    char k[48]; size_t n; const char *q;
    if (!S.m[m].nlic) return 1;
    lic_key(m, k, sizeof k); n = strlen(k);
    for (q = LIC_OK; (q = strstr(q, k)); q += n) if ((q == LIC_OK || q[-1] == ',') && (q[n] == ',' || !q[n])) return 1;
    return 0;
}
static void lic_accept(int m) {
    char k[48];
    if (lic_ok(m)) return;
    lic_key(m, k, sizeof k);
    if (LIC_OK[0]) strncat(LIC_OK, ",", sizeof LIC_OK - strlen(LIC_OK) - 1);
    strncat(LIC_OK, k, sizeof LIC_OK - strlen(LIC_OK) - 1);
    ini_set("licence_ok", LIC_OK); vlog(VLOG_INFO, "get", "%s: licence accepted", S.m[m].id);
}
/* the Hugging Face token: Windows' Credential Manager only (never voxup.ini, never the log) */
#define HF_CRED L"voxup:huggingface"
static int hf_token(char *out, size_t n) {
    PCREDENTIALW c = NULL; int ok = 0;
    if (CredReadW(HF_CRED, CRED_TYPE_GENERIC, 0, &c)) {
        if (c->CredentialBlobSize && c->CredentialBlobSize < n) { memcpy(out, c->CredentialBlob, c->CredentialBlobSize); out[c->CredentialBlobSize] = 0; ok = 1; }
        SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize); CredFree(c);
    }
    return ok;
}
static int hf_token_save(const char *t) {
    CREDENTIALW c; memset(&c, 0, sizeof c);
    c.Type = CRED_TYPE_GENERIC; c.TargetName = (LPWSTR)HF_CRED; c.CredentialBlobSize = (DWORD)strlen(t); c.CredentialBlob = (LPBYTE)t;
    c.Persist = CRED_PERSIST_LOCAL_MACHINE; c.UserName = (LPWSTR)L"huggingface";
    if (!CredWriteW(&c, 0)) { vlog(VLOG_ERR, "get", "could not keep the Hugging Face token in Credential Manager: %s", vlog_errno()); return 0; }
    vlog(VLOG_INFO, "get", "Hugging Face token kept in Windows' Credential Manager (%s)", "voxup:huggingface"); return 1;
}
/* a file's SHA-256 as hex (Windows' BCrypt); 0 when it could not be read */
static int sha256_file(const char *path, char hex[65]) {
    BCRYPT_ALG_HANDLE a = NULL; BCRYPT_HASH_HANDLE h = NULL; unsigned char d[32]; FILE *f; static unsigned char b[1 << 20]; size_t n; int i, ok = 0;
    if (!(f = fopen(path, "rb"))) return 0;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 && BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) == 0) {
        ok = 1;
        while ((n = fread(b, 1, sizeof b, f)) > 0) { if (BCryptHashData(h, b, (ULONG)n, 0)) { ok = 0; break; } if (S.dl_stop) { ok = -1; break; } }
        if (ok == 1 && BCryptFinishHash(h, d, 32, 0)) ok = 0;
    }
    if (h) BCryptDestroyHash(h); if (a) BCryptCloseAlgorithmProvider(a, 0);
    fclose(f);
    if (ok == 1) for (i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
    return ok;
}
/* one file; 1 = there, 0 = failed (dl_msg says why), -1 = stopped */
/* the token goes only to Hugging Face: the host is huggingface.co or ends in .huggingface.co, any case (review 3,
   P2-3: "huggingface.co.example.net" got it before) */
static int hf_host(const wchar_t *h) {
    size_t n = wcslen(h), k = wcslen(L".huggingface.co");
    return !_wcsicmp(h, L"huggingface.co") || (n > k && !_wcsicmp(h + n - k, L".huggingface.co"));
}
static int get_file(const MFile *f) {
    static HINTERNET net; static wchar_t wu[8192], path[8192]; wchar_t host[256], hdr[100];   /* signed CDN links run past 1024 (2026-11-22) */ URL_COMPONENTS uc; HINTERNET con = NULL, rq = NULL;
    char dst[MAX_PATH], part[MAX_PATH], dir[MAX_PATH]; long long have = 0; DWORD code = 0, sz = sizeof code, got; FILE *o = NULL; int r = 0;
    file_path(f, dst, sizeof dst); snprintf(part, sizeof part, "%s.part", dst);
    snprintf(dir, sizeof dir, "%s\\%s", P_SHARED, f->dir); mkdirs(dir);
    { WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExA(part, GetFileExInfoStandard, &fa)) have = ((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow; }
    if (have > f->size) have = 0;
    if (have == f->size && have > 0) {     /* all here already, never named (a check cut short, a crash): no request, the check (review 3, P2-1) */
        dl_say("%s is all here already: checking it", f->name); S.dl_done += have; goto whole; }
    if (!net) net = WinHttpOpen(L"voxup/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!net) net = WinHttpOpen(L"voxup/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!net) { dl_say("Could not use the internet (WinHTTP): %s", vlog_errno()); return 0; }
    MultiByteToWideChar(CP_UTF8, 0, f->url, -1, wu, 8192);
    {   int hop;    /* redirects followed here, not by WinHTTP: the token is decided again for every host (P2-3) */
        for (hop = 0; ; hop++) {
            DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_NEVER; int tok;
            memset(&uc, 0, sizeof uc); uc.dwStructSize = sizeof uc;
            uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 8192;
            { static wchar_t extra[8192]; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 8192;
              if (!WinHttpCrackUrl(wu, 0, 0, &uc)) { dl_say("Bad link for %s: %ls", f->name, wu); return 0; }
              wcsncat(path, extra, 8191 - wcslen(path)); }
            con = WinHttpConnect(net, host, uc.nPort, 0);
            if (con) rq = WinHttpOpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
            if (!rq) { dl_say("Could not reach %ls for %s: %s", host, f->name, vlog_errno()); goto done; }
            WinHttpSetTimeouts(rq, 30000, 30000, 60000, 120000);
            WinHttpSetOption(rq, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof pol);
            tok = hf_host(host);
            {   char tk[256]; int len = 0; wchar_t all[400]; all[0] = 0; code = 0;
                if (have) { swprintf(hdr, 100, L"Range: bytes=%lld-\r\n", have); wcscat(all, hdr); }
                if (tok && hf_token(tk, sizeof tk)) { wchar_t a[300]; swprintf(a, 300, L"Authorization: Bearer %hs\r\n", tk); wcscat(all, a); SecureZeroMemory(a, sizeof a); }
                SecureZeroMemory(tk, sizeof tk); len = (int)wcslen(all);
                if (!WinHttpSendRequest(rq, len ? all : WINHTTP_NO_ADDITIONAL_HEADERS, len ? (DWORD)-1L : 0, NULL, 0, 0, 0)) code = 1;
                SecureZeroMemory(all, sizeof all);
            }
            if (code == 1 || !WinHttpReceiveResponse(rq, NULL)) {
                dl_say("No answer for %s (%s): try Get again", f->name, vlog_errno()); goto done; }
            sz = sizeof code;
            WinHttpQueryHeaders(rq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) break;
            {   static wchar_t loc[8192], b[8192]; DWORD ls = sizeof loc;
                if (hop >= 8 || !WinHttpQueryHeaders(rq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, loc, &ls, WINHTTP_NO_HEADER_INDEX)) {
                    dl_say("%s: too many redirects, or one with no address (HTTP %lu)", f->name, code); goto done; }
                if (loc[0] == L'/' && loc[1] == L'/') { swprintf(b, 8192, L"%ls:%ls", uc.nScheme == INTERNET_SCHEME_HTTPS ? L"https" : L"http", loc); wcsncpy(wu, b, 8191); }   /* //host/path: the same scheme (review 4, P3-5) */
                else if (loc[0] == L'/') { swprintf(b, 8192, L"%ls://%ls:%u%ls", uc.nScheme == INTERNET_SCHEME_HTTPS ? L"https" : L"http", host, (unsigned)uc.nPort, loc); wcsncpy(wu, b, 8191); }
                else wcsncpy(wu, loc, 8191);
                wu[8191] = 0;
                vlog(VLOG_INFO, "get", "%s: redirected (HTTP %lu) to %ls", f->name, code, wu);
            }
            WinHttpCloseHandle(rq); rq = NULL; WinHttpCloseHandle(con); con = NULL;
        }
    }
    if (code == 401 || code == 403) { S.need_token = 1;
        dl_say("This model needs a free Hugging Face login: make one at https://huggingface.co/join, accept the model's terms on its page, then paste a read token below (%s, HTTP %lu).", f->name, code); goto done; }
    if (code == 416 && have > 0) {      /* the server has nothing past the part: it is whole only if it is the file's size */
        if (have == f->size) { S.dl_done += have; goto whole; }
        vlog(VLOG_WARN, "get", "%s: the server has %lld bytes or fewer, models.txt says %lld: the part is removed", part, have, f->size);
        if (!DeleteFileA(part)) vlog(VLOG_ERR, "get", "could not remove %s: %s", part, vlog_errno());
        dl_say("%s on the server is not the size models.txt says: the part was removed (HTTP 416).", f->name); goto done; }
    if (code == 200) have = 0;                     /* the whole file came, not the rest: start the part again */
    else if (code != 206) { dl_say("%s: the server said HTTP %lu", f->name, code); goto done; }
    if (!(o = fopen(part, have ? "ab" : "wb"))) { dl_say("Could not write %s: %s", part, vlog_errno()); goto done; }
    S.dl_done += have;
    for (;;) {
        static char b[1 << 20];
        if (S.dl_stop) { r = -1; goto done; }
        if (!WinHttpReadData(rq, b, sizeof b, &got)) { dl_say("%s broke off (%s): Get goes on from there", f->name, vlog_errno()); goto done; }
        if (!got) break;
        if (fwrite(b, 1, got, o) != got) { dl_say("Could not write %s (disk full?): %s", part, vlog_errno()); goto done; }
        have += got; S.dl_done += got;
        { static DWORD last; if (GetTickCount() - last > 500) { last = GetTickCount(); if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0); } }
    }
    fclose(o); o = NULL;
whole:
    if (have != f->size) { dl_say("%s came out %lld bytes, not %lld: kept as .part, Get tries again", f->name, have, f->size); goto done; }
    if (f->sha[0]) {     /* the file as its maker put it up: else the part goes (a bad one never gets a real name) */
        char hx[65]; int k;
        dl_say("Checking %s (SHA-256)...", f->name);
        if ((k = sha256_file(part, hx)) < 0) { r = -1; goto done; }
        if (!k) { dl_say("Could not read %s to check it: %s", part, vlog_errno()); goto done; }
        if (_stricmp(hx, f->sha)) {
            vlog(VLOG_ERR, "get", "%s: SHA-256 %s, models.txt says %s: the downloaded part is removed", part, hx, f->sha);
            if (!DeleteFileA(part)) vlog(VLOG_ERR, "get", "could not remove %s: %s", part, vlog_errno());
            dl_say("%s came out damaged (its checksum does not match): removed, Get starts it again.", f->name); goto done;
        }
        vlog(VLOG_INFO, "get", "%s: SHA-256 matches", f->name);
    }
    if (!MoveFileExA(part, dst, MOVEFILE_REPLACE_EXISTING)) { dl_say("Could not name %s: %s", dst, vlog_errno()); goto done; }
    vlog(VLOG_INFO, "get", "got %s (%lld bytes) from %s", dst, f->size, f->url);
    r = 1;
done:
    if (o) fclose(o);
    if (rq) WinHttpCloseHandle(rq);
    if (con) WinHttpCloseHandle(con);
    return r;
}
static DWORD WINAPI dl_worker(LPVOID arg) {
    int m = S.dl_model, i, r = 1; Model *M = &S.m[m]; ULARGE_INTEGER fr;
    (void)arg;
    mkdirs(P_SHARED);       /* else the first Get's check finds no folder and is skipped (review 3, P3-5) */
    if (GetDiskFreeSpaceExA(P_SHARED, &fr, NULL, NULL) && (long long)fr.QuadPart < S.dl_total + 2000000000LL)
        { dl_say("Not enough room for %s: it needs %.1f GB, %.1f GB are free (2 GB kept spare)", M->name, gb(S.dl_total), gb((long long)fr.QuadPart)); r = 0; }
    for (i = 0; r == 1 && i < M->nf; i++) {
        if (file_there(&M->f[i])) continue;
        dl_say("Getting %s: %s (%.1f GB)", M->name, M->f[i].name, gb(M->f[i].size));
        r = get_file(&M->f[i]);
    }
    check_ready();
    if (r == 1) { dl_say("%s is ready to draw.", M->name); InterlockedExchange(&S.dl_ready, m + 1); }
    else if (r < 0) dl_say("Stopped getting %s. Get goes on from where it stopped.", M->name);
    InterlockedExchange(&S.dl_busy, 0);
    if (S.wnd) PostMessageA(S.wnd, WM_APP, 0, 0);
    return 0;
}
static void start_get(int m) {
    HANDLE th;
    if (S.dl_busy || m < 0 || m >= S.nm || S.m[m].ready) return;
    if (!lic_ok(m)) { S.lic_ask = m + 1; return; }      /* the licence shown, one click to accept: never a download before */
    S.lic_ask = 0;
    if (!P_SHARED[0]) { dl_say("Set model_files = in voxup.ini first."); return; }
    S.dl_model = m; S.dl_total = model_missing(m); S.dl_done = 0; S.dl_stop = 0;
    InterlockedExchange(&S.dl_busy, 1);
    th = CreateThread(NULL, 0, dl_worker, NULL, 0, NULL);
    if (th) CloseHandle(th); else { InterlockedExchange(&S.dl_busy, 0); dl_say("Could not start getting it: %s", vlog_errno()); }
}

static void choose_palette(void);
static const char *TEST_PICK;      /* the self-test's answer to a folder or file picker (--pick-folder, --pick-file) */
