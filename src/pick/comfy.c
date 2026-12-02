/* pick/comfy.c: moved out of pick.c unchanged (2026-12-02); pick.c includes it in this place: one translation unit as before */
/* ---------------------------------------------------------------- ComfyUI over HTTP (WinHTTP) */
static HINTERNET hs, hc;
static int http(const wchar_t *verb, const char *path, const void *body, DWORD blen, const wchar_t *hdr, Buf *out, DWORD tmo) {
    wchar_t wp[2048]; HINTERNET rq; DWORD code = 0, sz = sizeof code, got;
    if (!hs) { hs = WinHttpOpen(L"voxup", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0); hc = hs ? WinHttpConnect(hs, L"127.0.0.1", PORT, 0) : NULL; }
    if (!hc) return 0;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, 2048);
    rq = WinHttpOpenRequest(hc, verb, wp, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!rq) return 0;
    WinHttpSetTimeouts(rq, (int)tmo, (int)tmo, (int)tmo, (int)tmo);
    if (!WinHttpSendRequest(rq, hdr ? hdr : WINHTTP_NO_ADDITIONAL_HEADERS, hdr ? (DWORD)-1L : 0, (LPVOID)body, blen, blen, 0) || !WinHttpReceiveResponse(rq, NULL)) { WinHttpCloseHandle(rq); return 0; }
    WinHttpQueryHeaders(rq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
    if (out) {
        out->n = 0;
        for (;;) {
            char b[65536];
            if (!WinHttpReadData(rq, b, sizeof b, &got) || !got) break;
            buf_add(out, b, got);
        }
        if (!out->p) buf_add(out, "", 0);
    }
    WinHttpCloseHandle(rq);
    return (int)code;
}
/* the string value of "key" in a JSON text, from `from` on; 0 if not there */
static const char *jstr(const char *j, const char *key, char *o, int n) {
    char k[64]; const char *p; int i = 0;
    snprintf(k, sizeof k, "\"%s\"", key);
    if (!j || !(p = strstr(j, k))) return NULL;
    p += strlen(k);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return NULL;
    for (p++; *p && *p != '"' && i < n - 1; p++) { if (*p == '\\' && p[1]) p++; o[i++] = *p; }
    o[i] = 0; return p;
}
static void json_esc(Buf *b, const char *s) {
    buf_str(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s; char e[8];
        if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; buf_add(b, e, 2); }
        else if (c < 0x20) { snprintf(e, sizeof e, "\\u%04x", c); buf_str(b, e); }
        else buf_add(b, s, 1);
    }
    buf_str(b, "\"");
}
static void url_esc(char *o, int n, const char *s) {
    int i = 0;
    for (; *s && i < n - 4; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') o[i++] = (char)c;
        else i += snprintf(o + i, (size_t)(n - i), "%%%02X", c);
    }
    o[i] = 0;
}

