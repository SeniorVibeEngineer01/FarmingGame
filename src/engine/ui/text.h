#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <algorithm>
#include <cmath>
#include <cassert>
#include <vector>
extern uint32_t g_glyphRectsDrawn;
class Text {
public:
    enum Face { Compact, Reading };

    explicit Text(const int scale = 3, const SDL_Color color = {255, 255, 255, 255}, const int gap = 1,
                  SDL_Renderer *renderer = nullptr, Face face = Compact)
        : scale(std::max(1, scale)), color(color), gap(std::max(0, gap)), renderer(renderer), face(face) {
    }

    void setScale(const int newScale) {
        assert(scale > 0);
        this->scale = newScale;
    }

    void setColor(const SDL_Color newColor) {
        this->color = newColor;
    }

    void setGap(const int newGap) {
        assert(gap >= 0);
        this->gap = newGap;
    }

    [[nodiscard]] int measureTextWidth(const std::string &text) const {
        int width = 0;
        bool first = true;
        for (const char ch: text) {
            if (ch == '\n') break;
            const Glyph *glyph = getGlyph(ch);
            if (!first) width += gap * scale;
            width += glyph->width * scale;
            first = false;
        }
        return width;
    }

    [[nodiscard]] int lineHeight() const {
        return (face==Reading ? 9 : 5)*scale;
    }

    // Centre single-line labels on their ink. Keep space under the baseline
    // for the tails of letters in names and punctuation in prices.
    [[nodiscard]] int labelHeight(const std::string& value) const {
        if (face==Reading && value.find_first_of("gjpqy,;")==std::string::npos) return 7*scale;
        return lineHeight();
    }

    // Use whole font pixels. A compact label at 2x is still larger than
    // shrinking a long 7-row caption to 1x on a narrow control.
    void fitLabel(const std::string& value, float width, float height, int requested) {
        face=Reading;
        scale=std::max(1,requested);
        const auto fits=[&] { return labelHeight(value)<=height && measureTextWidth(value)<=width; };
        while (scale>1 && !fits()) --scale;
        if (scale>1) return;
        const bool legible=fits();
        face=Compact;
        scale=std::clamp(requested,1,2);
        if (scale==2 && fits()) return;
        scale=1;
        if (legible) face=Reading;
    }

    [[nodiscard]] std::vector<std::string> wrap(const std::string& value, float width) const {
        std::vector<std::string> lines;
        for (auto start=value.find_first_not_of(' ');start!=std::string::npos;) {
            const auto end=value.find(' ',start);
            const auto word=value.substr(start,end-start);
            if (lines.empty() || measureTextWidth(lines.back()+" "+word)>width)
                lines.push_back(word);
            else lines.back()+=" "+word;
            if (end==std::string::npos) break;
            start=value.find_first_not_of(' ',end);
        }
        return lines;
    }

    void drawText(const float x, const float y, const std::string &text,
                  const bool withBG = true,
                  const SDL_Color bg = {0, 0, 0, 160},
                  const int padding = 6) const {
        assert(renderer && "Text::renderer is null");

        // Draw the background
        if (withBG && bg.a > 0) {
            int blockW = 0, blockH = 0;
            measureBlock(text, blockW, blockH);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, bg.r, bg.g, bg.b, bg.a);
            const SDL_FRect bgRect{
                x - static_cast<float>(padding),
                y - static_cast<float>(padding),
                static_cast<float>(blockW + padding * 2),
                static_cast<float>(blockH + padding * 2)
            };
            SDL_RenderFillRect(renderer, &bgRect);
        }

        // Batch Glyphs: Collect all pixels into a buffer first
        // Static buffer reuses memory to prevent allocation every frame
        static std::vector<SDL_FRect> glyphRects;
        glyphRects.clear();
        // Reserve a rough estimate (e.g., 100 chars * 15 pixels/char)
        if (glyphRects.capacity() < 1500) {
            glyphRects.reserve(1500);
        }

        float penX = std::round(x), penY = std::round(y);
        bool firstInLine = true;

        for (const char ch: text) {
            if (ch == '\n') {
                penX = std::round(x);
                penY += static_cast<float>(lineHeight());
                firstInLine = true;
                continue;
            }
            const Glyph *glyph = getGlyph(ch);
            if (!firstInLine) {
                penX += static_cast<float>(gap) * static_cast<float>(scale);
            }

            // Decode bitmap bits into renderable rectangles
            for (int row = 0; row < (face==Reading ? 9 : 5); ++row) {
                for (int col = 0; col < glyph->width; ++col) {
                    if (glyph->rows[row] & (1u << (glyph->width - 1 - col))) {
                        glyphRects.push_back({
                            penX + static_cast<float>(col) * static_cast<float>(scale),
                            penY + static_cast<float>(row) * static_cast<float>(scale),
                            static_cast<float>(scale),
                            static_cast<float>(scale)
                        });
                    }
                }
            }

            penX += static_cast<float>(glyph->width * scale);
            firstInLine = false;
        }

        // Draw every pixel in one call
        if (!glyphRects.empty()) {
            g_glyphRectsDrawn += static_cast<uint32_t>(glyphRects.size()); // Increment counter
            SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
            SDL_RenderFillRects(renderer, glyphRects.data(), static_cast<int>(glyphRects.size()));
        }
    }

    // Simple FPS overlay
    void drawFPSOverlay(const double fps, int x) const {
        int fpsInt = static_cast<int>(std::round(fps));
        if (fpsInt < 0) fpsInt = 0;
        const std::string text = "FPS " + std::to_string(fpsInt);
        drawText(x, 10, text);
    }

    // Compute size
    void measureBlock(const std::string &text, int &outW, int &outH) const {
        int maxW = 0;
        int curW = 0;
        int lines = 1;
        bool firstInLine = true;

        for (const char ch: text) {
            if (ch == '\n') {
                maxW = std::max(maxW, curW);
                curW = 0;
                firstInLine = true;
                ++lines;
                continue;
            }
            const Glyph *glyph = getGlyph(ch);
            if (!firstInLine) curW += gap * scale;
            curW += glyph->width * scale;
            firstInLine = false;
        }
        maxW = std::max(maxW, curW);
        outW = maxW;
        outH = lines * lineHeight();
    }

    int getScale() const { return scale; }

private:
    struct Glyph {
        uint8_t rows[9];
        uint8_t width;
    };
    static constexpr Glyph readingFont[]{
#include "reading_font.inc"
    };
    static_assert(sizeof(readingFont)/sizeof(Glyph)==95);

    // Digits
    static constexpr Glyph GLYPH_0{{0b111, 0b101, 0b101, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_1{{0b010, 0b110, 0b010, 0b010, 0b111}, 3};
    static constexpr Glyph GLYPH_2{{0b111, 0b001, 0b111, 0b100, 0b111}, 3};
    static constexpr Glyph GLYPH_3{{0b111, 0b001, 0b111, 0b001, 0b111}, 3};
    static constexpr Glyph GLYPH_4{{0b101, 0b101, 0b111, 0b001, 0b001}, 3};
    static constexpr Glyph GLYPH_5{{0b111, 0b100, 0b111, 0b001, 0b111}, 3};
    static constexpr Glyph GLYPH_6{{0b111, 0b100, 0b111, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_7{{0b111, 0b001, 0b010, 0b100, 0b100}, 3};
    static constexpr Glyph GLYPH_8{{0b111, 0b101, 0b111, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_9{{0b111, 0b101, 0b111, 0b001, 0b111}, 3};

    // Uppercase A–Z
    static constexpr Glyph GLYPH_A{{0b111, 0b101, 0b111, 0b101, 0b101}, 3};
    static constexpr Glyph GLYPH_B{{0b111, 0b101, 0b110, 0b101, 0b110}, 3};
    static constexpr Glyph GLYPH_C{{0b111, 0b100, 0b100, 0b100, 0b111}, 3};
    static constexpr Glyph GLYPH_D{{0b110, 0b101, 0b101, 0b101, 0b110}, 3};
    static constexpr Glyph GLYPH_E{{0b111, 0b100, 0b111, 0b100, 0b111}, 3};
    static constexpr Glyph GLYPH_F{{0b111, 0b100, 0b111, 0b100, 0b100}, 3};
    static constexpr Glyph GLYPH_G{{0b111, 0b100, 0b101, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_H{{0b101, 0b101, 0b111, 0b101, 0b101}, 3};
    static constexpr Glyph GLYPH_I{{0b111, 0b010, 0b010, 0b010, 0b111}, 3};
    static constexpr Glyph GLYPH_J{{0b111, 0b001, 0b001, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_K{{0b101, 0b110, 0b100, 0b110, 0b101}, 3};
    static constexpr Glyph GLYPH_L{{0b100, 0b100, 0b100, 0b100, 0b111}, 3};
    static constexpr Glyph GLYPH_M{{0b101, 0b111, 0b111, 0b101, 0b101}, 3};
    static constexpr Glyph GLYPH_N{{0b101, 0b111, 0b111, 0b111, 0b101}, 3};
    static constexpr Glyph GLYPH_O{{0b111, 0b101, 0b101, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_P{{0b111, 0b101, 0b111, 0b100, 0b100}, 3};
    static constexpr Glyph GLYPH_Q{{0b111, 0b101, 0b101, 0b111, 0b001}, 3};
    static constexpr Glyph GLYPH_R{{0b111, 0b101, 0b111, 0b110, 0b101}, 3};
    static constexpr Glyph GLYPH_S{{0b111, 0b100, 0b111, 0b001, 0b111}, 3};
    static constexpr Glyph GLYPH_T{{0b111, 0b010, 0b010, 0b010, 0b010}, 3};
    static constexpr Glyph GLYPH_U{{0b101, 0b101, 0b101, 0b101, 0b111}, 3};
    static constexpr Glyph GLYPH_V{{0b101, 0b101, 0b101, 0b101, 0b010}, 3};
    static constexpr Glyph GLYPH_W{{0b101, 0b101, 0b111, 0b111, 0b101}, 3};
    static constexpr Glyph GLYPH_X{{0b101, 0b101, 0b010, 0b101, 0b101}, 3};
    static constexpr Glyph GLYPH_Y{{0b101, 0b101, 0b010, 0b010, 0b010}, 3};
    static constexpr Glyph GLYPH_Z{{0b111, 0b001, 0b010, 0b100, 0b111}, 3};

    // Punctuation
    static constexpr Glyph GLYPH_SPACE{{0b00, 0b00, 0b00, 0b00, 0b00}, 2};
    static constexpr Glyph GLYPH_DOT{{0b0, 0b0, 0b0, 0b0, 0b1}, 1};
    static constexpr Glyph GLYPH_COMMA{{0b0, 0b0, 0b0, 0b1, 0b1}, 1};
    static constexpr Glyph GLYPH_COLON{{0b1, 0b0, 0b0, 0b0, 0b1}, 1};
    static constexpr Glyph GLYPH_SEMI{{0b1, 0b0, 0b0, 0b1, 0b1}, 1};
    static constexpr Glyph GLYPH_EXCL{{0b1, 0b1, 0b1, 0b0, 0b1}, 1};
    static constexpr Glyph GLYPH_QUESTION{{0b111, 0b001, 0b010, 0b000, 0b010}, 3};
    static constexpr Glyph GLYPH_AT{{0b111, 0b001, 0b101, 0b111, 0b100}, 3};
    static constexpr Glyph GLYPH_HASH{{0b101, 0b111, 0b101, 0b111, 0b101}, 3};
    static constexpr Glyph GLYPH_DOLLAR{{0b010, 0b111, 0b010, 0b111, 0b010}, 3};
    static constexpr Glyph GLYPH_PERCENT{{0b101, 0b001, 0b010, 0b100, 0b101}, 3};
    static constexpr Glyph GLYPH_AMP{{0b110, 0b100, 0b011, 0b101, 0b011}, 3};
    static constexpr Glyph GLYPH_STAR{{0b000, 0b101, 0b010, 0b101, 0b000}, 3};
    static constexpr Glyph GLYPH_PLUS{{0b000, 0b010, 0b111, 0b010, 0b000}, 3};
    static constexpr Glyph GLYPH_MINUS{{0b000, 0b000, 0b111, 0b000, 0b000}, 3};
    static constexpr Glyph GLYPH_SLASH{{0b001, 0b001, 0b010, 0b100, 0b100}, 3};
    static constexpr Glyph GLYPH_BACKSLASH{{0b100, 0b100, 0b010, 0b001, 0b001}, 3};
    static constexpr Glyph GLYPH_EQUALS{{0b000, 0b111, 0b000, 0b111, 0b000}, 3};
    static constexpr Glyph GLYPH_LESS{{0b001, 0b010, 0b100, 0b010, 0b001}, 3};
    static constexpr Glyph GLYPH_GREATER{{0b100, 0b010, 0b001, 0b010, 0b100}, 3};
    static constexpr Glyph GLYPH_LPAREN{{0b010, 0b100, 0b100, 0b100, 0b010}, 3};
    static constexpr Glyph GLYPH_RPAREN{{0b010, 0b001, 0b001, 0b001, 0b010}, 3};
    static constexpr Glyph GLYPH_LBRACK{{0b110, 0b100, 0b100, 0b100, 0b110}, 3};
    static constexpr Glyph GLYPH_RBRACK{{0b011, 0b001, 0b001, 0b001, 0b011}, 3};
    static constexpr Glyph GLYPH_LBRACE{{0b011, 0b010, 0b110, 0b010, 0b011}, 3};
    static constexpr Glyph GLYPH_RBRACE{{0b110, 0b010, 0b011, 0b010, 0b110}, 3};
    static constexpr Glyph GLYPH_QUOTE{{0b101, 0b101, 0b000, 0b000, 0b000}, 3};
    static constexpr Glyph GLYPH_APOS{{0b1, 0b0, 0b0, 0b0, 0b0}, 1};
    static constexpr Glyph GLYPH_CARET{{0b010, 0b101, 0b000, 0b000, 0b000}, 3};
    static constexpr Glyph GLYPH_UNDER{{0b000, 0b000, 0b000, 0b000, 0b111}, 3};
    static constexpr Glyph GLYPH_GRAVE{{0b1, 0b0, 0b0, 0b0, 0b0}, 1};
    static constexpr Glyph GLYPH_TILDE{{0b000, 0b011, 0b110, 0b000, 0b000}, 3};
    static constexpr Glyph GLYPH_PIPE{{0b1, 0b1, 0b1, 0b1, 0b1}, 1};

    // Fallback
    static constexpr Glyph GLYPH_UNKNOWN{{0b111, 0b001, 0b010, 0b000, 0b010}, 3};

    // Map ASCII to glyphs
    const Glyph *getGlyph(char c) const {
        if (face==Reading) return &readingFont[(c>=' ' && c<='~' ? c : '?')-' '];
        // Map lowercase to uppercase
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 32);
        }

        switch (c) {
            // Space and punctuation
            case ' ': return &GLYPH_SPACE;
            case '.': return &GLYPH_DOT;
            case ',': return &GLYPH_COMMA;
            case ':': return &GLYPH_COLON;
            case ';': return &GLYPH_SEMI;
            case '!': return &GLYPH_EXCL;
            case '?': return &GLYPH_QUESTION;
            case '@': return &GLYPH_AT;
            case '#': return &GLYPH_HASH;
            case '$': return &GLYPH_DOLLAR;
            case '%': return &GLYPH_PERCENT;
            case '&': return &GLYPH_AMP;
            case '*': return &GLYPH_STAR;
            case '+': return &GLYPH_PLUS;
            case '-': return &GLYPH_MINUS;
            case '/': return &GLYPH_SLASH;
            case '\\': return &GLYPH_BACKSLASH;
            case '=': return &GLYPH_EQUALS;
            case '<': return &GLYPH_LESS;
            case '>': return &GLYPH_GREATER;
            case '(': return &GLYPH_LPAREN;
            case ')': return &GLYPH_RPAREN;
            case '[': return &GLYPH_LBRACK;
            case ']': return &GLYPH_RBRACK;
            case '{': return &GLYPH_LBRACE;
            case '}': return &GLYPH_RBRACE;
            case '"': return &GLYPH_QUOTE;
            case '\'': return &GLYPH_APOS;
            case '^': return &GLYPH_CARET;
            case '_': return &GLYPH_UNDER;
            case '`': return &GLYPH_GRAVE;
            case '~': return &GLYPH_TILDE;
            case '|': return &GLYPH_PIPE;

            // Digits
            case '0': return &GLYPH_0;
            case '1': return &GLYPH_1;
            case '2': return &GLYPH_2;
            case '3': return &GLYPH_3;
            case '4': return &GLYPH_4;
            case '5': return &GLYPH_5;
            case '6': return &GLYPH_6;
            case '7': return &GLYPH_7;
            case '8': return &GLYPH_8;
            case '9': return &GLYPH_9;

            // Uppercase letters
            case 'A': return &GLYPH_A;
            case 'B': return &GLYPH_B;
            case 'C': return &GLYPH_C;
            case 'D': return &GLYPH_D;
            case 'E': return &GLYPH_E;
            case 'F': return &GLYPH_F;
            case 'G': return &GLYPH_G;
            case 'H': return &GLYPH_H;
            case 'I': return &GLYPH_I;
            case 'J': return &GLYPH_J;
            case 'K': return &GLYPH_K;
            case 'L': return &GLYPH_L;
            case 'M': return &GLYPH_M;
            case 'N': return &GLYPH_N;
            case 'O': return &GLYPH_O;
            case 'P': return &GLYPH_P;
            case 'Q': return &GLYPH_Q;
            case 'R': return &GLYPH_R;
            case 'S': return &GLYPH_S;
            case 'T': return &GLYPH_T;
            case 'U': return &GLYPH_U;
            case 'V': return &GLYPH_V;
            case 'W': return &GLYPH_W;
            case 'X': return &GLYPH_X;
            case 'Y': return &GLYPH_Y;
            case 'Z': return &GLYPH_Z;

            default: return &GLYPH_UNKNOWN;
        }
    }

    int scale = 1;
    SDL_Color color;
    int gap = 0;
    SDL_Renderer *renderer = nullptr;
    Face face;
};
