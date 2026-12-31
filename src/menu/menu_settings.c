#include "menu/menu_settings.h"

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_LIMIT (1024 * 1024)

static char *copy_text(const char *text)
{
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);

    if (copy != NULL)
        memcpy(copy, text, size);
    return copy;
}

void menu_settings_free(MenuSettings *settings)
{
    int i;

    for (i = 0; i < settings->count; ++i) {
        free(settings->entries[i].key);
        free(settings->entries[i].value);
    }
    free(settings->entries);
    memset(settings, 0, sizeof *settings);
}

const char *menu_settings_get(const MenuSettings *settings, const char *key)
{
    int i;

    for (i = 0; i < settings->count; ++i)
        if (strcmp(settings->entries[i].key, key) == 0)
            return settings->entries[i].value;
    return NULL;
}

int menu_settings_set(MenuSettings *settings, const char *key, const char *value)
{
    char *copy = copy_text(value);
    int i;

    if (copy == NULL)
        return 0;
    for (i = 0; i < settings->count; ++i) {
        if (strcmp(settings->entries[i].key, key) == 0) {
            free(settings->entries[i].value);
            settings->entries[i].value = copy;
            return 1;
        }
    }
    if (settings->count == settings->capacity) {
        int capacity = settings->capacity ? settings->capacity * 2 : 64;
        void *entries = realloc(settings->entries, (size_t)capacity * sizeof *settings->entries);
        if (entries == NULL) {
            free(copy);
            return 0;
        }
        settings->entries = entries;
        settings->capacity = capacity;
    }
    settings->entries[settings->count].key = copy_text(key);
    settings->entries[settings->count].value = copy;
    if (settings->entries[settings->count].key == NULL) {
        free(copy);
        return 0;
    }
    ++settings->count;
    return 1;
}

/* ---- reading --------------------------------------------------------------- */

static const char *skip_space(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        ++p;
    return p;
}

static const char *read_hex4(const char *p, unsigned *value)
{
    int i;

    *value = 0;
    for (i = 0; i < 4; ++i, ++p) {
        int digit = *p >= '0' && *p <= '9' ? *p - '0'
                  : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10
                  : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
        if (digit < 0)
            return NULL;
        *value = *value * 16 + (unsigned)digit;
    }
    return p;
}

static char *put_utf8(char *out, unsigned c)
{
    if (c < 0x80) {
        *out++ = (char)c;
    } else if (c < 0x800) {
        *out++ = (char)(0xC0 | c >> 6);
        *out++ = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        *out++ = (char)(0xE0 | c >> 12);
        *out++ = (char)(0x80 | (c >> 6 & 0x3F));
        *out++ = (char)(0x80 | (c & 0x3F));
    } else {
        *out++ = (char)(0xF0 | c >> 18);
        *out++ = (char)(0x80 | (c >> 12 & 0x3F));
        *out++ = (char)(0x80 | (c >> 6 & 0x3F));
        *out++ = (char)(0x80 | (c & 0x3F));
    }
    return out;
}

/* A string at p, which becomes the caller's; no escape is shorter than what it
 * stands for. Returns the text after it, or NULL. */
static const char *read_string(const char *p, char **text)
{
    const char *end = p + 1;
    char *out;

    *text = NULL;
    if (*p != '"')
        return NULL;
    while (*end != '"') {
        if (*end == '\0' || (*end == '\\' && *++end == '\0'))
            return NULL;
        ++end;
    }
    out = *text = malloc((size_t)(end - p));
    if (out == NULL)
        return NULL;
    for (++p; p < end;) {
        unsigned c, low;
        if ((unsigned char)*p < 0x20)
            goto bad;
        if (*p != '\\') {
            *out++ = *p++;
            continue;
        }
        switch (p[1]) {
        case '"': case '\\': case '/': *out++ = p[1]; break;
        case 'b': *out++ = '\b'; break;
        case 'f': *out++ = '\f'; break;
        case 'n': *out++ = '\n'; break;
        case 'r': *out++ = '\r'; break;
        case 't': *out++ = '\t'; break;
        case 'u':
            p = read_hex4(p + 2, &c);
            if (p == NULL || c == 0)
                goto bad;
            if (c >= 0xD800 && c < 0xDC00) {
                if (p[0] != '\\' || p[1] != 'u' || (p = read_hex4(p + 2, &low)) == NULL ||
                    low < 0xDC00 || low > 0xDFFF)
                    goto bad;
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
            } else if (c >= 0xDC00 && c < 0xE000) {
                goto bad;
            }
            out = put_utf8(out, c);
            continue;
        default:
            goto bad;
        }
        p += 2;
    }
    *out = '\0';
    return end + 1;
bad:
    free(*text);
    *text = NULL;
    return NULL;
}

static const char *read_entries(const char *p, MenuSettings *settings)
{
    if (*p != '{')
        return NULL;
    p = skip_space(p + 1);
    if (*p == '}')
        return p + 1;
    for (;;) {
        char *key = NULL, *value = NULL;
        int kept = 0;

        p = read_string(p, &key);
        if (p != NULL && *(p = skip_space(p)) == ':')
            p = read_string(skip_space(p + 1), &value);
        else
            p = NULL;
        if (p != NULL)
            kept = menu_settings_set(settings, key, value);
        free(key);
        free(value);
        if (!kept)
            return NULL;
        p = skip_space(p);
        if (*p == '}')
            return p + 1;
        if (*p != ',')
            return NULL;
        p = skip_space(p + 1);
    }
}

int menu_settings_parse(MenuSettings *settings, const char *text, int version)
{
    const char *p = skip_space(text);
    int versions = 0, objects = 0;

    memset(settings, 0, sizeof *settings);
    if (*p != '{')
        return 0;
    p = skip_space(p + 1);
    for (;;) {
        char *name = NULL;
        int is_version, is_settings;

        p = read_string(p, &name);
        if (p == NULL)
            goto bad;
        is_version = strcmp(name, "version") == 0;
        is_settings = strcmp(name, "settings") == 0;
        free(name);
        p = skip_space(p);
        if (*p != ':')
            goto bad;
        p = skip_space(p + 1);
        if (is_version) {
            char *end;
            if (*p < '0' || *p > '9' || strtol(p, &end, 10) != version)
                goto bad;
            p = end;
            ++versions;
        } else if (is_settings) {
            p = read_entries(p, settings);
            if (p == NULL)
                goto bad;
            ++objects;
        } else {
            goto bad;
        }
        p = skip_space(p);
        if (*p == '}')
            break;
        if (*p != ',')
            goto bad;
        p = skip_space(p + 1);
    }
    if (versions == 1 && objects == 1 && *skip_space(p + 1) == '\0')
        return 1;
bad:
    menu_settings_free(settings);
    return 0;
}

int menu_settings_load(MenuSettings *settings, const wchar_t *path, int version)
{
    HANDLE file = CreateFileW(path, GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER size;
    DWORD got = 0;
    char *text = NULL;
    int ok = 0;

    memset(settings, 0, sizeof *settings);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= FILE_LIMIT)
        text = malloc((size_t)size.QuadPart + 1);
    if (text != NULL && ReadFile(file, text, (DWORD)size.QuadPart, &got, NULL) &&
        got == (DWORD)size.QuadPart) {
        text[got] = '\0';
        ok = strlen(text) == got && menu_settings_parse(settings, text, version);
    }
    CloseHandle(file);
    free(text);
    return ok;
}

/* ---- writing --------------------------------------------------------------- */

static void write_string(FILE *file, const char *text)
{
    const unsigned char *p;

    fputc('"', file);
    for (p = (const unsigned char *)text; *p; ++p) {
        if (*p == '"' || *p == '\\')
            fprintf(file, "\\%c", *p);
        else if (*p < 0x20)
            fprintf(file, "\\u%04x", *p);
        else
            fputc(*p, file);
    }
    fputc('"', file);
}

int menu_settings_save(const MenuSettings *settings, const wchar_t *path, int version)
{
    wchar_t temporary[1100];
    FILE *file = NULL;
    int i, ok;

    if (_snwprintf_s(temporary, 1100, _TRUNCATE, L"%s.menu-%lu.tmp", path,
                     (unsigned long)GetCurrentProcessId()) < 0 ||
        _wfopen_s(&file, temporary, L"wb") != 0 || file == NULL)
        return 0;
    fprintf(file, "{\n  \"version\": %d,\n  \"settings\": {", version);
    for (i = 0; i < settings->count; ++i) {
        fputs(i ? ",\n    " : "\n    ", file);
        write_string(file, settings->entries[i].key);
        fputs(": ", file);
        write_string(file, settings->entries[i].value);
    }
    fputs(settings->count ? "\n  }\n}\n" : "}\n}\n", file);
    ok = !ferror(file);
    ok = fclose(file) == 0 && ok;
    ok = ok && MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok)
        DeleteFileW(temporary);
    return ok;
}
