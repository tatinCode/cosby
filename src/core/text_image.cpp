#include "core/text_image.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QGlyphRun>
#include <QPainterPathStroker>
#include <QRawFont>
#include <QTextLayout>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <cmath>

namespace {
    // Antialiasing reaches a little past the shapes.
    constexpr int antialias_margin = 2;
}

text_block::text_block(const QString& text, const text_style& style) : m_style(style){
    if(!style.family.isEmpty()){
        m_font.setFamilies({style.family});
    }

    m_font.setPixelSize(std::max(1, int(std::lround(style.size * text_supersample))));
    m_font.setBold(style.bold);
    m_font.setItalic(style.italic);
    m_font.setStyleStrategy(QFont::PreferAntialias);

    m_spacing = style.letter_spacing * text_supersample;

    const QFontMetricsF metrics(m_font);
    m_line_height = metrics.lineSpacing();

    // Lines aligned in a box as wide as the widest.
    const QStringList lines = text.split('\n');
    double width = 0.0;

    for(const QString& line : lines){
        width = std::max(width, line_width(line));
    }

    m_box = QSizeF(width, m_line_height * lines.size());

    for(qsizetype i = 0; i < lines.size(); ++i){
        const double free = width - line_width(lines.at(i));
        const double x = m_style.align == text_align::left   ? 0.0
                       : m_style.align == text_align::center ? free / 2.0
                                                             : free;

        m_lines.append({lines.at(i), QPointF(x, m_line_height * i + metrics.ascent())});
    }

    // The margin: what reaches past the box on either side (letters, the
    // outline, the shadow), the same on opposite sides.
    const QRectF ink = letter_shapes().boundingRect();
    const double outline = style.outline * text_supersample;
    const QPointF shadow = style.shadow * text_supersample;

    const double left = std::max(0.0, -ink.left()) + outline + std::max(0.0, -shadow.x());
    const double right = std::max(0.0, ink.right() - m_box.width()) + outline + std::max(0.0, shadow.x());
    const double top = std::max(0.0, -ink.top()) + outline + std::max(0.0, -shadow.y());
    const double bottom = std::max(0.0, ink.bottom() - m_box.height()) + outline + std::max(0.0, shadow.y());

    const int margin_x = int(std::ceil(std::max(left, right))) + antialias_margin;
    const int margin_y = int(std::ceil(std::max(top, bottom))) + antialias_margin;

    m_image = QSize(int(std::ceil(m_box.width())) + 2 * margin_x, int(std::ceil(m_box.height())) + 2 * margin_y);

    // Centred exactly, so the box's centre is the image's.
    m_box_offset = QPointF((m_image.width() - m_box.width()) / 2.0, (m_image.height() - m_box.height()) / 2.0);
}

QSizeF text_block::size() const{
    return m_box / text_supersample;
}

QSizeF text_block::margin() const{
    return QSizeF(m_box_offset.x(), m_box_offset.y()) / text_supersample;
}

QSizeF text_block::image_size() const{
    return QSizeF(m_image) / text_supersample;
}

bool text_block::too_large() const{
    return m_image.width() > max_text_image_side || m_image.height() > max_text_image_side;
}

QList<QPair<QString, double>> text_block::graphemes(const QString& line) const{
    const QFontMetricsF metrics(m_font);
    QList<QPair<QString, double>> result;

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, line);
    qsizetype start = 0;

    while(finder.toNextBoundary() != -1){
        const qsizetype end = finder.position();
        const double x = metrics.horizontalAdvance(line.left(start)) + m_spacing * result.size();

        result.append({line.mid(start, end - start), x});
        start = end;
    }

    return result;
}

double text_block::line_width(const QString& line) const{
    if(line.isEmpty()){
        return 0.0;
    }

    const qsizetype count = m_spacing == 0.0 ? 1 : graphemes(line).size();
    return std::max(0.0, QFontMetricsF(m_font).horizontalAdvance(line) + m_spacing * (count - 1));
}

QPainterPath text_block::letter_shapes() const{
    QPainterPath shapes;
    shapes.setFillRule(Qt::WindingFill);   // overlapping letters don't cut holes

    for(const placed_line& line : m_lines){
        if(m_spacing == 0.0){
            // Whole, so kerning and joined scripts come out right.
            shapes.addText(line.origin, m_font, line.text);
            continue;
        }

        for(const auto& [grapheme, x] : graphemes(line.text)){
            shapes.addText(line.origin + QPointF(x, 0.0), m_font, grapheme);
        }
    }

    return shapes;
}

QImage text_block::image() const{
    if(too_large()){
        return {};
    }

    QImage image(m_image, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainterPath shapes = letter_shapes();
    shapes.translate(m_box_offset);

    QPainterPath outline;

    if(m_style.outline > 0.0){
        QPainterPathStroker stroker;
        stroker.setWidth(2.0 * m_style.outline * text_supersample);   // half of it is under the letters
        stroker.setJoinStyle(Qt::RoundJoin);
        stroker.setCapStyle(Qt::RoundCap);
        outline = stroker.createStroke(shapes);
    }

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);

    if(!m_style.shadow.isNull()){
        // Drawn solid, then faded as one: where the outline and the letters
        // overlap, a see-through shadow doesn't get darker.
        QImage shadow(m_image, QImage::Format_ARGB32_Premultiplied);
        shadow.fill(Qt::transparent);

        QColor solid = m_style.shadow_color;
        solid.setAlpha(255);

        QPainter sp(&shadow);
        sp.setRenderHint(QPainter::Antialiasing);
        sp.setPen(Qt::NoPen);
        sp.setBrush(solid);
        sp.drawPath(outline);
        sp.drawPath(shapes);
        sp.end();

        p.setOpacity(m_style.shadow_color.alphaF());
        p.drawImage(m_style.shadow * text_supersample, shadow);
        p.setOpacity(1.0);
    }

    p.setBrush(m_style.outline_color);
    p.drawPath(outline);
    p.setBrush(m_style.color);
    p.drawPath(shapes);

    return image;
}

QList<text_block::letter> text_block::letters() const{
    const QFontMetricsF metrics(m_font);
    QList<letter> result;

    for(qsizetype i = 0; i < m_lines.size(); ++i){
        const placed_line& line = m_lines.at(i);
        const double middle = m_line_height * (i + 0.5);

        for(const auto& [grapheme, x] : graphemes(line.text)){
            if(grapheme.trimmed().isEmpty()){
                continue;
            }

            const double center_x = line.origin.x() + x + metrics.horizontalAdvance(grapheme) / 2.0;
            result.append({grapheme, QPointF(center_x, middle) / text_supersample});
        }
    }

    return result;
}

text_block::font_gaps text_block::gaps() const{
    font_gaps gaps;
    const QString own = QRawFont::fromFont(m_font).familyName();

    for(const placed_line& line : m_lines){
        if(line.text.isEmpty()){
            continue;
        }

        // The same layout QPainterPath::addText() draws with, so the fonts
        // it picks are the ones in the image.
        QTextLayout layout(line.text, m_font);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();

        const auto runs = layout.glyphRuns(-1, -1, QTextLayout::RetrieveGlyphIndexes | QTextLayout::RetrieveStringIndexes);

        for(const QGlyphRun& run : runs){
            const QString family = run.rawFont().familyName();
            const QList<quint32> glyphs = run.glyphIndexes();
            const QList<qsizetype> indexes = run.stringIndexes();

            for(qsizetype i = 0; i < glyphs.size() && i < indexes.size(); ++i){
                const qsizetype at = indexes.at(i);
                const QString character = line.text.mid(at, line.text.at(at).isHighSurrogate() ? 2 : 1);

                if(character.trimmed().isEmpty()){
                    continue;
                }

                // Glyph 0 is the font's "missing" box.
                if(glyphs.at(i) == 0){
                    if(!gaps.nowhere.contains(character)){
                        gaps.nowhere << character;
                    }
                }
                else if(family != own){
                    if(!gaps.elsewhere.contains(character)){
                        gaps.elsewhere << character;
                    }
                    if(!gaps.families.contains(family)){
                        gaps.families << family;
                    }
                }
            }
        }
    }

    return gaps;
}
