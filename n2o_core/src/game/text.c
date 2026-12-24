/* Module 7: the game's words, by the numbers of LANG\ELANG.TXT, and how long texts are broken into lines. */
#include "menu_local.h"

#include <stdio.h>
#include <string.h>

typedef struct { uint32_t number, offset; } text_line;

static struct { const char *data; const text_line *line; uint32_t count, size; } words;

void n2o_text_open(const n2o_pack *pack)
{
    memset(&words, 0, sizeof words);
    uint32_t size = 0;
    const char *data = pack ? n2o_pack_find(pack, "text/english", &size) : NULL;
    if (!data || size < 5 || data[size - 1]) {
        plat_log("n2o.pak has no text: convert the disc again");
        return;
    }
    const uint32_t count = *(const uint32_t *)(const void *)data;
    if (count > (size - 4) / sizeof(text_line)) {
        plat_log("the text of n2o.pak is damaged");
        return;
    }
    words.data = data;
    words.size = size;
    words.count = count;
    words.line = (const text_line *)(const void *)(data + 4);
}

const char *n2o_text(int number)
{
    uint32_t low = 0, high = words.count;
    while (low < high) {
        const uint32_t middle = (low + high) / 2;
        if (words.line[middle].number < (uint32_t)number)
            low = middle + 1;
        else
            high = middle;
    }
    const bool found = low < words.count && words.line[low].number == (uint32_t)number && words.line[low].offset < words.size;
    return found ? words.data + words.line[low].offset : "";
}

char *n2o_text_fill(char *out, size_t size, const char *form, const int32_t *numbers, const char *word)
{
    size_t n = 0;
    while (*form && n + 1 < size) {
        if (form[0] == '%' && form[1] == 'd' && numbers)
            n += (size_t)snprintf(out + n, size - n, "%d", (int)*numbers++);
        else if (form[0] == '%' && form[1] == 's' && word)
            n += (size_t)snprintf(out + n, size - n, "%s", word);
        else {
            out[n++] = *form++;
            continue;
        }
        form += 2;
    }
    out[n < size ? n : size - 1] = '\0';
    return out;
}

float n2o_text_measure(const char *text, float scale)
{
    char plain[2] = { 0, 0 };
    float width = 0.0f;
    for (; *text; text++) {
        plain[0] = *text;
        if (*text != '[' && *text != ']')
            width += n2o_flat_text_width(plain, scale);
    }
    return width;
}

/* What a mark of a help text becomes: \1 to \4 are buttons, \6 to \9 arrows, which the letters do not have. */
static const char *mark_of(char mark)
{
    static const char *const k_mark[10] = { "", "^", "#", "@", "%", "", "up", "down", "left", "right" };
    return mark >= '0' && mark <= '9' ? k_mark[mark - '0'] : "";
}

int n2o_text_wrap(const char *text, float width, menu_line *out, int most)
{
    int count = 0;
    bool narrow = false;
    char line[sizeof out->text] = "", word[sizeof out->text] = "";
    for (bool last = false; !last && count < most; text++) {
        const char c = *text;
        const bool turn = c == '\\' && text[1] == '0', margin = c == '\\' && text[1] == '5';
        last = !c;
        if (c && c != ' ' && c != '\n' && !turn && !margin) {
            char mark[2] = { c, 0 };
            const char *add = mark;
            if (c == '\\' && text[1])
                add = mark_of(*++text);
            if (strlen(word) + strlen(add) < sizeof word)
                strcat(word, add);
            continue;
        }
        /* The end of a word: it goes on this line, or starts the next. */
        const float room = narrow ? width - 16.0f : width;
        if (*word && *line && (strlen(line) + strlen(word) + 2 > sizeof line ||
                               n2o_text_measure(line, 1.0f) + 4.0f + n2o_text_measure(word, 1.0f) > room)) {
            out[count].narrow = narrow;
            strcpy(out[count++].text, line);
            *line = '\0';
        }
        if (*word) {
            if (*line)
                strcat(line, " ");
            strcat(line, word);
            *word = '\0';
        }
        if ((turn || last) && *line && count < most) {
            out[count].narrow = narrow;
            strcpy(out[count++].text, line);
            *line = '\0';
        }
        narrow ^= margin;
        text += turn || margin;
    }
    return count;
}
