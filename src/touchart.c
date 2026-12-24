/* The signs for touch.c, drawn with the system's own fonts and lines, as sharp as the screen is. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <math.h>
#include <stdlib.h>
#include "host_data.h"
#include "touch.h"

enum { ACROSS = 6, CELL = 152 };        /* points; the stick is the largest */
static const float radius[SIGNS] = {[SIGN_STICK] = 72, [SIGN_KNOB] = 32, [SIGN_1] = 29, [SIGN_2] = 29, [SIGN_3] = 29, [SIGN_4] = 29, [SIGN_BLOCK] = 33, [SIGN_STYLE] = 26,
    [SIGN_THROW] = 26, [SIGN_PICK_UP] = 26, [SIGN_PAUSE] = 17, [SIGN_BACK] = 17, [SIGN_RUN] = 20, [SIGN_INTERACT] = 36, [SIGN_PUNCH] = 29, [SIGN_ITEMS] = 26, [SIGN_SKIP] = 26, [SIGN_TURN_LEFT] = 29, [SIGN_TURN_RIGHT] = 29, [SIGN_SUPER] = 29};
enum { DOWN = (2 * SIGNS + ACROSS - 1) / ACROSS };

void touch_part(int sign, int pressed, float part[4]) {
    int i = sign * 2 + (pressed != 0);
    float r = radius[sign] + 2, x = (i % ACROSS + 0.5f) * CELL, y = (i / ACROSS + 0.5f) * CELL;
    part[0] = (x - r) / (ACROSS * CELL); part[1] = (y - r) / (DOWN * CELL); part[2] = 2 * r / (ACROSS * CELL); part[3] = 2 * r / (DOWN * CELL);
}

static void words(CGContextRef c, const char* text, float x, float y, float size, float grey) {
    CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, size, 0);
    CGFloat color[2] = {grey, 1};
    CGColorSpaceRef space = CGColorSpaceCreateDeviceGray();
    CGColorRef ink = CGColorCreate(space, color);
    CFStringRef s = CFStringCreateWithCString(0, text, kCFStringEncodingUTF8);
    const void *names[] = {kCTFontAttributeName, kCTForegroundColorAttributeName}, *values[] = {font, ink};
    CFDictionaryRef how = CFDictionaryCreate(0, names, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef a = CFAttributedStringCreate(0, s, how);
    CTLineRef line = CTLineCreateWithAttributedString(a);
    CGSize wide = CTLineGetBoundsWithOptions(line, 0).size;
    CGContextSetTextPosition(c, x - wide.width / 2, y - CTFontGetCapHeight(font) / 2);
    CTLineDraw(line, c);
    CFRelease(line); CFRelease(a); CFRelease(how); CFRelease(s); CGColorRelease(ink); CGColorSpaceRelease(space); CFRelease(font);
}

unsigned char* touch_picture(float dots, int* w, int* h) {
    static const char* const said[SIGNS] = {[SIGN_BLOCK] = "BLOCK", [SIGN_STYLE] = "STYLE", [SIGN_THROW] = "THROW", [SIGN_PICK_UP] = "PICK", [SIGN_RUN] = "RUN", [SIGN_INTERACT] = "INTERACT", [SIGN_PUNCH] = "PUNCH", [SIGN_ITEMS] = "ITEMS", [SIGN_SKIP] = "SKIP", [SIGN_SUPER] = "SUPER"};
    *w = (int)(ACROSS * CELL * dots); *h = (int)(DOWN * CELL * dots);
    unsigned char* pixels = calloc(*w * *h, 4);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = pixels ? CGBitmapContextCreate(pixels, *w, *h, 8, *w * 4, space, kCGImageAlphaPremultipliedLast) : 0;
    CGColorSpaceRelease(space);
    if (c == 0) { free(pixels); return 0; }
    CGContextScaleCTM(c, *w / (float)(ACROSS * CELL), *h / (float)(DOWN * CELL));
    CGContextSetLineJoin(c, kCGLineJoinRound); CGContextSetLineCap(c, kCGLineCapRound);
    for (int i = 0; i < 2 * SIGNS; i++) {
        int sign = i / 2, lit = i & 1;
        float x = (i % ACROSS + 0.5f) * CELL, y = (DOWN - i / ACROSS - 0.5f) * CELL, r = radius[sign], q = r * 0.4f, ink = lit ? 0.05f : 1;      /* here up is up */
        CGContextSetRGBFillColor(c, lit || sign == SIGN_KNOB, lit || sign == SIGN_KNOB, lit || sign == SIGN_KNOB, lit ? 0.85f : sign == SIGN_STICK ? 0.27f : 0.37f);
        CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.85f);
        CGContextSetLineWidth(c, 1.7f);
        CGContextAddEllipseInRect(c, CGRectMake(x - r, y - r, 2 * r, 2 * r));
        CGContextDrawPath(c, kCGPathFillStroke);
        CGContextSetRGBStrokeColor(c, ink, ink, ink, 0.92f); CGContextSetRGBFillColor(c, ink, ink, ink, 0.92f);
        CGContextSetLineWidth(c, 3);
        if (sign == SIGN_1) CGContextStrokeRect(c, CGRectMake(x - q, y - q, 2 * q, 2 * q));
        if (sign == SIGN_2) { CGContextMoveToPoint(c, x, y + q * 1.15f); CGContextAddLineToPoint(c, x + q * 1.1f, y - q * 0.75f); CGContextAddLineToPoint(c, x - q * 1.1f, y - q * 0.75f); CGContextClosePath(c); CGContextStrokePath(c); }
        if (sign == SIGN_3) { CGContextMoveToPoint(c, x - q, y - q); CGContextAddLineToPoint(c, x + q, y + q); CGContextMoveToPoint(c, x - q, y + q); CGContextAddLineToPoint(c, x + q, y - q); CGContextStrokePath(c); }
        if (sign == SIGN_4) CGContextStrokeEllipseInRect(c, CGRectMake(x - q * 1.05f, y - q * 1.05f, 2.1f * q, 2.1f * q));
        if (sign == SIGN_PAUSE) for (int k = -1; k <= 1; k += 2) CGContextFillRect(c, CGRectMake(x + k * 4 - 1.75f, y - 6.5f, 3.5f, 13));
        if (sign == SIGN_BACK) { CGContextMoveToPoint(c, x + 3, y + 7); CGContextAddLineToPoint(c, x - 4, y); CGContextAddLineToPoint(c, x + 3, y - 7); CGContextStrokePath(c); }
        if (sign == SIGN_TURN_LEFT || sign == SIGN_TURN_RIGHT) {       /* most of a circle, with the arrow's head at the top */
            float way = sign == SIGN_TURN_RIGHT ? 1 : -1, round = 11.5f;
            for (int k = 0; k <= 40; k++) {
                float a = (0.95f - 1.45f * k / 40) * (float)M_PI, px = x - way * round * cosf(a), py = y - round * sinf(a);
                if (k) CGContextAddLineToPoint(c, px, py); else CGContextMoveToPoint(c, px, py);
            }
            CGContextStrokePath(c);
            CGContextMoveToPoint(c, x + way * 9, y + round); CGContextAddLineToPoint(c, x, y + round + 6.5f); CGContextAddLineToPoint(c, x, y + round - 6.5f); CGContextClosePath(c); CGContextFillPath(c);
        }
        if (said[sign]) words(c, said[sign], x, y + (sign == SIGN_PICK_UP ? 7 : 0), sign == SIGN_INTERACT || sign == SIGN_RUN ? 11.5f : r > 30 ? 14 : 12.5f, ink);
        if (sign == SIGN_PICK_UP) words(c, "UP", x, y - 7, 12.5f, ink);
    }
    CGContextRelease(c);
    return pixels;          /* the colours are already less where the picture is see-through */
}
