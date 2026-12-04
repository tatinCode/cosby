#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPair>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>

// Text drawn into images for text sprites. No files, no script values.
//
// Images are drawn at text_supersample times the size asked for, and the
// sprites show them at 1 / text_supersample: osu! scales storyboards up to
// the screen (2.25x at 1080p), and the extra pixels keep the text sharp.
inline constexpr double text_supersample = 2.0;

// Bigger images are refused: osu! (and graphics cards) struggle with them.
inline constexpr int max_text_image_side = 8192;

enum class text_align { left, center, right };

// Sizes are storyboard pixels (osu!'s 640x480 space).
struct text_style{
    QString family;             // an installed or loaded font family; empty: the app's font
    double size{32.0};          // the font's pixel size
    QColor color{Qt::white};    // white by default, so color() commands can tint it
    bool bold{false};
    bool italic{false};

    double outline{0.0};        // around the letters; 0: none
    QColor outline_color{Qt::black};

    QPointF shadow;             // offset; (0, 0): none
    QColor shadow_color{0, 0, 0, 128};

    double letter_spacing{0.0}; // extra space between letters
    text_align align{text_align::left};     // of the lines of multi-line text
};

/**
 * A text laid out in `style`: lines split at '\n', each line aligned in a
 * box as wide as the widest. image() draws it with a transparent margin
 * around that box, the same on opposite sides (so the box's centre is the
 * image's centre), wide enough for the outline, the shadow and letters that
 * reach past their box (italics, accents).
 */
class text_block{
    public:
        text_block(const QString& text, const text_style& style);

        // Storyboard pixels:
        // the laid-out text (the box), without the margin;
        QSizeF size() const;
        // the margin on each side: left and right are margin().width();
        QSizeF margin() const;
        // the image's size: size() plus the margins.
        QSizeF image_size() const;
        // True when the image would be bigger than max_text_image_side.
        bool too_large() const;

        // At text_supersample; a null image when too_large().
        QImage image() const;

        // A letter of the text (a grapheme, so "é" or an emoji stays whole);
        // spaces are left out.
        struct letter{
            QString text;
            QPointF center;     // of its box, from the text's box's top-left (storyboard px)
        };

        QList<letter> letters() const;

        // Characters style.family doesn't have, each once, in reading order
        // (spaces left out). Qt draws them in another font when one has them.
        struct font_gaps{
            QStringList elsewhere;      // drawn in another font
            QStringList families;       // ... these ones
            QStringList nowhere;        // no font has them: drawn as a box

            bool empty() const { return elsewhere.isEmpty() && nowhere.isEmpty(); }
        };

        font_gaps gaps() const;

    private:
        struct placed_line{
            QString text;
            QPointF origin;     // where its baseline starts, from the box's top-left
        };

        text_style m_style;

        // The rest is at text_supersample.
        QFont m_font;
        double m_spacing{0.0};      // letter_spacing
        double m_line_height{0.0};
        QList<placed_line> m_lines;
        QSizeF m_box;               // the laid-out text
        QSize m_image;              // the image, margins included
        QPointF m_box_offset;       // where the box starts in the image

        // Graphemes of a line with where each starts, from the line's start.
        QList<QPair<QString, double>> graphemes(const QString& line) const;
        double line_width(const QString& line) const;
        // The letters' shapes, from the box's top-left.
        QPainterPath letter_shapes() const;
};
