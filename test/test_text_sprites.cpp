#include "core/osb_writer.h"
#include "core/scene_player.h"
#include "core/text_image.h"
#include "project/asset_check.h"
#include "project/asset_paths.h"
#include "project/storyboard_export.h"
#include "project/text_files.h"
#include "scripting/script_host.h"
#include "cosby_test.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QImage>
#include <QPainter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

namespace {
    bool write_file(const QString& path, const QByteArray& data){
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    }

    // Pixels that are mostly `colour` (and fully opaque).
    int pixels_like(const QImage& image, const QColor& colour){
        const QImage plain = image.convertToFormat(QImage::Format_ARGB32);
        int count = 0;

        for(int y = 0; y < plain.height(); ++y){
            for(int x = 0; x < plain.width(); ++x){
                const QColor c = plain.pixelColor(x, y);
                count += c.alpha() == 255 && std::abs(c.red() - colour.red()) < 8
                      && std::abs(c.green() - colour.green()) < 8 && std::abs(c.blue() - colour.blue()) < 8;
            }
        }

        return count;
    }

    // A font file of this computer, for tests that need one; empty when
    // there's none.
    QString some_font_file(){
        QStringList folders = QStandardPaths::standardLocations(QStandardPaths::FontsLocation);
        folders << QStringLiteral("/usr/share/fonts") << QStringLiteral("/usr/local/share/fonts")
                << QStringLiteral("C:/Windows/Fonts") << QStringLiteral("/System/Library/Fonts")
                << QStringLiteral("/Library/Fonts");

        QStringList found;

        for(const QString& folder : folders){
            QDirIterator it(folder, {QStringLiteral("*.ttf")}, QDir::Files, QDirIterator::Subdirectories);

            while(it.hasNext()){
                found << it.next();
            }
        }

        found.sort();
        return found.value(0);
    }

    command scale_command(double v0, double v1, int t0 = 0, int t1 = 1000){
        command cmd;
        cmd.type = cmd_t::scale;
        cmd.t0 = t0;
        cmd.t1 = t1;
        cmd.v0 = v0;
        cmd.v1 = v1;
        return cmd;
    }

    command fade_command(int t0, int t1){
        command cmd;
        cmd.type = cmd_t::fade;
        cmd.t0 = t0;
        cmd.t1 = t1;
        cmd.v0 = 1;
        cmd.v1 = 1;
        return cmd;
    }

    // The .osb's lines for the only sprite, without the "Sprite," line.
    QStringList command_lines(const scene& sc){
        QStringList lines;
        bool in_sprite = false;

        for(const QString& line : write_osb(sc).split('\n')){
            if(line.startsWith(QStringLiteral("Sprite,"))){
                in_sprite = true;
            }
            else if(in_sprite && line.startsWith(' ')){
                lines << line;
            }
            else if(in_sprite){
                break;
            }
        }

        return lines;
    }

    scene one_text_sprite(){
        scene sc;
        sc.add_sprite(QStringLiteral("sb/text/a-12345678.png"), layer_t::foreground, origin_t::center, 320, 240);
        sc.sprites[0].image_scale = 0.5;
        return sc;
    }
}

// Drawing text into images (core/text_image.h).
class TestTextImage : public QObject{
    Q_OBJECT

    private slots:
        void images_are_drawn_bigger_than_they_show(){
            text_style style;
            style.size = 30;

            const text_block block(QStringLiteral("Hello"), style);
            const QImage image = block.image();

            QVERIFY(!image.isNull());
            QCOMPARE(QSizeF(image.size()), block.image_size() * text_supersample);
            QVERIFY(block.size().height() > style.size);    // a line, accents and descenders included
            QVERIFY(block.size().height() < style.size * 2);

            // White letters on nothing.
            QVERIFY(pixels_like(image, Qt::white) > 100);
            QCOMPARE(qAlpha(image.pixel(0, 0)), 0);
            QCOMPARE(qAlpha(image.pixel(image.width() - 1, image.height() - 1)), 0);
        }

        void the_text_is_centred_in_its_image(){
            text_style style;
            style.size = 24;
            style.italic = true;
            style.shadow = QPointF(6, 3);

            const text_block block(QStringLiteral("Wave"), style);

            // The same margin on opposite sides, wide enough for the shadow.
            QCOMPARE(block.image_size().width(), block.size().width() + 2 * block.margin().width());
            QCOMPARE(block.image_size().height(), block.size().height() + 2 * block.margin().height());
            QVERIFY(block.margin().width() >= 6);
            QVERIFY(block.margin().height() >= 3);
        }

        void outlines_and_shadows_are_drawn(){
            text_style plain;
            plain.size = 30;

            text_style styled = plain;
            styled.outline = 3;
            styled.outline_color = Qt::red;
            styled.shadow = QPointF(4, 4);
            styled.shadow_color = QColor(0, 0, 255);

            const text_block before(QStringLiteral("OK"), plain);
            const text_block after(QStringLiteral("OK"), styled);

            QCOMPARE(pixels_like(before.image(), Qt::red), 0);
            QVERIFY(pixels_like(after.image(), Qt::red) > 50);
            QVERIFY(pixels_like(after.image(), Qt::blue) > 20);
            QVERIFY(pixels_like(after.image(), Qt::white) > 50);   // the letters stay on top
            QVERIFY(after.margin().width() >= before.margin().width() + 3 + 4);
        }

        void letters_go_left_to_right_without_spaces(){
            text_style style;
            style.size = 20;

            const text_block block(QStringLiteral("A B  C"), style);
            const QList<text_block::letter> letters = block.letters();

            QCOMPARE(letters.size(), qsizetype(3));
            QCOMPARE(letters.at(0).text, QStringLiteral("A"));
            QCOMPARE(letters.at(2).text, QStringLiteral("C"));
            QVERIFY(letters.at(0).center.x() < letters.at(1).center.x());
            QVERIFY(letters.at(1).center.x() < letters.at(2).center.x());

            for(const auto& letter : letters){
                QCOMPARE(letter.center.y(), block.size().height() / 2);
                QVERIFY(letter.center.x() > 0 && letter.center.x() < block.size().width());
            }
        }

        void letters_keep_accents_with_their_letter(){
            const text_block block(QStringLiteral("e\u0301a"), text_style{});
            const QList<text_block::letter> letters = block.letters();

            QCOMPARE(letters.size(), qsizetype(2));
            QCOMPARE(letters.at(0).text, QStringLiteral("e\u0301"));
        }

        void letter_spacing_adds_space_between_letters(){
            text_style style;
            const text_block tight(QStringLiteral("abcd"), style);

            style.letter_spacing = 10;
            const text_block wide(QStringLiteral("abcd"), style);

            QCOMPARE(wide.size().width(), tight.size().width() + 30);

            const auto a = wide.letters();
            const auto b = tight.letters();
            QCOMPARE(a.at(3).center.x() - a.at(0).center.x(), b.at(3).center.x() - b.at(0).center.x() + 30);
        }

        void lines_are_aligned_in_the_widest(){
            auto first_letter_x = [](text_align align){
                text_style style;
                style.align = align;
                const text_block block(QStringLiteral("i\nwide line"), style);
                return block.letters().at(0).center.x();
            };

            const double left = first_letter_x(text_align::left);
            const double center = first_letter_x(text_align::center);
            const double right = first_letter_x(text_align::right);

            QVERIFY(left < center);
            QVERIFY(center < right);

            text_style style;
            const text_block block(QStringLiteral("i\nwide line"), style);
            const auto letters = block.letters();
            QVERIFY(letters.at(1).center.y() > letters.at(0).center.y());    // "w" is on the next line
            QCOMPARE(letters.at(1).center.y() - letters.at(0).center.y(), block.size().height() / 2);
        }

        void huge_text_is_refused(){
            text_style style;
            style.size = 3000;

            const text_block block(QStringLiteral("too big"), style);
            QVERIFY(block.too_large());
            QVERIFY(block.image().isNull());
        }
};

// Where text images go (project/text_files.h).
class TestTextFiles : public QObject{
    Q_OBJECT

    private slots:
        void names_are_readable_and_stable(){
            const QString path = text_image_path(QStringLiteral("Hello, World!"), QStringLiteral("style"));

            QVERIFY(path.startsWith(QStringLiteral("sb/text/hello-world-")));
            QVERIFY(path.endsWith(QStringLiteral(".png")));
            QCOMPARE(path.size(), QStringLiteral("sb/text/hello-world-12345678.png").size());

            QCOMPARE(text_image_path(QStringLiteral("Hello, World!"), QStringLiteral("style")), path);
            QVERIFY(text_image_path(QStringLiteral("Hello, World!"), QStringLiteral("other")) != path);
            QVERIFY(text_image_path(QStringLiteral("Hello World"), QStringLiteral("style")) != path);

            QVERIFY(text_image_path(QStringLiteral("♪"), {}).startsWith(QStringLiteral("sb/text/text-")));
            QVERIFY(text_image_path(QString(40, 'a'), {}).startsWith(QStringLiteral("sb/text/%1-").arg(QString(24, 'a'))));
        }

        void settings_that_change_nothing_make_no_new_file(){
            text_style a;
            text_style b;
            b.outline_color = Qt::red;      // no outline
            b.shadow_color = Qt::blue;      // no shadow

            QCOMPARE(text_style_key(a, {}), text_style_key(b, {}));

            b.outline = 1;
            QVERIFY(text_style_key(a, {}) != text_style_key(b, {}));
            QVERIFY(text_style_key(a, {}) != text_style_key(a, QStringLiteral("font file")));
        }

        void unused_images_are_removed(){
            QTemporaryDir dir;
            const QImage image(4, 4, QImage::Format_ARGB32_Premultiplied);

            QString error;
            QVERIFY(write_text_image(dir.path(), QStringLiteral("sb/text/a-1.png"), image, &error));
            QVERIFY(write_text_image(dir.path(), QStringLiteral("sb/text/b-2.png"), image, &error));
            QVERIFY(write_file(dir.filePath("sb/text/notes.txt"), "mine"));
            QVERIFY(write_file(dir.filePath("sb/other.png"), "mine"));

            scene sc;
            sc.add_sprite(QStringLiteral("sb/text/a-1.png"), layer_t::foreground, origin_t::center, 0, 0);

            remove_unused_text_images(dir.path(), sc);

            QVERIFY(QFile::exists(dir.filePath("sb/text/a-1.png")));
            QVERIFY(!QFile::exists(dir.filePath("sb/text/b-2.png")));
            QVERIFY(QFile::exists(dir.filePath("sb/text/notes.txt")));
            QVERIFY(QFile::exists(dir.filePath("sb/other.png")));
        }

        void font_files_are_told_from_font_names(){
            QVERIFY(is_font_file_name(QStringLiteral("fonts/title.ttf")));
            QVERIFY(is_font_file_name(QStringLiteral("Title.OTF")));
            QVERIFY(is_font_file_name(QStringLiteral("fonts/title")));
            QVERIFY(!is_font_file_name(QStringLiteral("Arial")));
            QVERIFY(!is_font_file_name(QStringLiteral("DejaVu Sans")));
        }

        void font_files_are_known_by_their_contents(){
            const QString system_font = some_font_file();

            if(system_font.isEmpty()){
                QSKIP("no .ttf font on this computer");
            }

            QTemporaryDir dir;
            QVERIFY(QDir().mkpath(dir.filePath("a")));
            QVERIFY(QFile::copy(system_font, dir.filePath("a/one.ttf")));
            QVERIFY(QFile::copy(system_font, dir.filePath("two.ttf")));

            const auto one = load_font_file(dir.filePath("a/one.ttf"), nullptr);
            const auto two = load_font_file(dir.filePath("two.ttf"), nullptr);

            QVERIFY(one.has_value());
            QVERIFY(!one->family.isEmpty());
            QCOMPARE(two->identity, one->identity);     // the same font anywhere

            QCOMPARE(font_files({dir.path()}), QStringList({QStringLiteral("a/one.ttf"), QStringLiteral("two.ttf")}));

            QVERIFY(write_file(dir.filePath("fake.ttf"), "not a font"));
            QString error;
            QVERIFY(!load_font_file(dir.filePath("fake.ttf"), &error).has_value());
            QVERIFY2(error.contains(QStringLiteral("isn't a font")), qPrintable(error));
        }
};

// SceneApi.text() and SceneApi.letters().
class TestTextSprites : public QObject{
    Q_OBJECT

    private:
        QTemporaryDir m_generated;

        std::optional<script_error> run(script_host& host, const QString& code, const QStringList& folders = {}){
            script_sources sources;
            sources.texts.insert(QStringLiteral("main.js"), code);
            sources.generated_folder = m_generated.path();
            sources.asset_folders = folders;
            return host.evaluate(sources);
        }

        // The error of running `code`, or empty when it ran.
        QString error_of(const QString& code, const QStringList& folders = {}){
            script_host host;
            const auto error = run(host, code, folders);
            return error ? error->message : QString();
        }

        QImage image_of(const sprite& s){
            return QImage(QDir(m_generated.path()).filePath(s.path));
        }

    private slots:
        void text_is_a_sprite_with_its_image(){
            script_host host;
            const auto error = run(host, QStringLiteral(
                    "const t = SceneApi.text('Hello', { size: 20, layer: 'Background' });\n"
                    "t.fade('Linear', 0, 1000, 1, 1);\n"));
            QVERIFY2(!error, error ? qPrintable(error->message) : "");

            const auto& sprites = host.current_scene().sprites;
            QCOMPARE(sprites.size(), qsizetype(1));

            const sprite& s = sprites.at(0);
            QVERIFY(s.path.startsWith(QStringLiteral("sb/text/hello-")));
            QCOMPARE(s.image_scale, 1.0 / text_supersample);
            QCOMPARE(s.name, QStringLiteral("Hello"));
            QCOMPARE(s.layer, layer_t::background);
            QCOMPARE(s.origin, origin_t::center);
            QCOMPARE(s.x, 320.0);
            QCOMPARE(s.source.line, 1);
            QCOMPARE(s.cmds.size(), qsizetype(1));

            const QImage image = image_of(s);
            QVERIFY(!image.isNull());

            text_style style;
            style.size = 20;
            style.family = QFontInfo(QFont()).family();
            QCOMPARE(QSizeF(image.size()), text_block(QStringLiteral("Hello"), style).image_size() * text_supersample);
        }

        void the_same_text_shares_its_image(){
            script_host host;
            QVERIFY(!run(host, QStringLiteral(
                    "SceneApi.text('Same');\n"
                    "SceneApi.text('Same', { x: 10, name: 'second' });\n"
                    "SceneApi.text('Same', { color: '#ff0000' });\n")));

            const auto& sprites = host.current_scene().sprites;
            QCOMPARE(sprites.at(0).path, sprites.at(1).path);
            QVERIFY(sprites.at(2).path != sprites.at(0).path);
            QCOMPARE(sprites.at(1).name, QStringLiteral("second"));

            QVERIFY(pixels_like(image_of(sprites.at(2)), Qt::red) > 20);
        }

        void letters_are_a_sprite_each(){
            script_host host;
            const auto error = run(host, QStringLiteral(
                    "const l = SceneApi.letters('a b a', { size: 24 });\n"
                    "l.forEach((s, i) => s.fade('Linear', i * 100, i * 100 + 500, 0, 1));\n"));
            QVERIFY2(!error, error ? qPrintable(error->message) : "");

            const auto& sprites = host.current_scene().sprites;
            QCOMPARE(sprites.size(), qsizetype(3));
            QCOMPARE(sprites.at(0).path, sprites.at(2).path);     // both "a"
            QVERIFY(sprites.at(1).path != sprites.at(0).path);
            QCOMPARE(sprites.at(1).name, QStringLiteral("b"));
            QCOMPARE(sprites.at(2).cmds.at(0).t0, 200);

            for(const sprite& s : sprites){
                QCOMPARE(s.origin, origin_t::center);
                QCOMPARE(s.image_scale, 1.0 / text_supersample);
                QVERIFY(qFuzzyCompare(s.y, 240.0));     // one line, centred on the position
            }

            QVERIFY(sprites.at(0).x < sprites.at(1).x);
            QVERIFY(sprites.at(1).x < sprites.at(2).x);
            QVERIFY(qFuzzyCompare((sprites.at(0).x + sprites.at(2).x) / 2, 320.0));    // symmetric, so centred
        }

        void letters_sit_where_the_text_would(){
            script_host host;
            QVERIFY(!run(host, QStringLiteral(
                    "SceneApi.letters('AB', { origin: 'TopLeft', x: 100, y: 50, name: 'title' });\n")));

            const auto& sprites = host.current_scene().sprites;

            text_style style;
            style.family = QFontInfo(QFont()).family();
            const text_block block(QStringLiteral("AB"), style);
            const auto letters = block.letters();

            QCOMPARE(sprites.size(), qsizetype(2));
            QVERIFY(qFuzzyCompare(sprites.at(0).x, 100 + block.margin().width() + letters.at(0).center.x()));
            QVERIFY(qFuzzyCompare(sprites.at(1).y, 50 + block.margin().height() + letters.at(1).center.y()));
            QCOMPARE(sprites.at(1).name, QStringLiteral("title: B"));
        }

        void mistakes_are_explained(){
            QVERIFY(error_of(QStringLiteral("SceneApi.text('');")).contains(QStringLiteral("the text is empty")));
            QVERIFY(error_of(QStringLiteral("SceneApi.letters('   ');")).contains(QStringLiteral("the text is empty")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text(12);")).contains(QStringLiteral("text must be text")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { colour: [1, 2, 3] });"))
                    .contains(QStringLiteral("Did you mean \"color\"")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { color: [300, 0, 0] });"))
                    .contains(QStringLiteral("0-255")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { color: 'red' });"))
                    .contains(QStringLiteral("[r, g, b] or \"#rrggbb\"")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { size: 0 });")).contains(QStringLiteral("size must be above 0")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { bold: 1 });")).contains(QStringLiteral("bold must be true or false")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { align: 'rigth' });"))
                    .contains(QStringLiteral("Did you mean \"right\"")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { outline: { widht: 2 } });"))
                    .contains(QStringLiteral("outline: unknown option \"widht\". Did you mean \"width\"")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { shadow: { opacity: 2 } });"))
                    .contains(QStringLiteral("opacity must be 0-1")));
            QVERIFY(error_of(QStringLiteral("SceneApi.letters('a', { origin: 'Middel' });"))
                    .contains(QStringLiteral("Unknown origin")));
            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { size: 4000 });"))
                    .contains(QStringLiteral("more than 8192 on a side")));

            const QString font = error_of(QStringLiteral("SceneApi.text('a', { font: 'No Such Font At All' });"));
            QVERIFY2(font.contains(QStringLiteral("no installed font is called \"No Such Font At All\"")), qPrintable(font));

            QVERIFY(error_of(QStringLiteral("SceneApi.text('a', { font: 'fonts/title.ttf' });"))
                    .contains(QStringLiteral("open a project")));
        }

        void errors_point_at_the_line(){
            script_host host;
            const auto error = run(host, QStringLiteral("\n\nSceneApi.letters('a', { size: -1 });\n"));

            QVERIFY(error.has_value());
            QCOMPARE(error->where.line, 3);
        }

        void installed_fonts_are_found_by_name(){
            const QString family = QFontInfo(QFont()).family();
            const QString code = QStringLiteral("SceneApi.text('a', { font: '%1' });").arg(family.toUpper());

            QCOMPARE(error_of(code), QString());
        }

        void font_files_come_from_the_project(){
            const QString system_font = some_font_file();

            if(system_font.isEmpty()){
                QSKIP("no .ttf font on this computer");
            }

            QTemporaryDir assets;
            QVERIFY(QDir().mkpath(assets.filePath("fonts")));
            QVERIFY(QFile::copy(system_font, assets.filePath("fonts/title.ttf")));

            script_host host;
            const auto error = run(host, QStringLiteral("SceneApi.text('Hi', { font: 'fonts/title.ttf' });"), {assets.path()});
            QVERIFY2(!error, error ? qPrintable(error->message) : "");
            QVERIFY(!image_of(host.current_scene().sprites.at(0)).isNull());

            const QString typo = error_of(QStringLiteral("SceneApi.text('Hi', { font: 'fonts/titel.ttf' });"), {assets.path()});
            QVERIFY2(typo.contains(QStringLiteral("not found in assets/ or beatmap/. Did you mean \"fonts/title.ttf\"")),
                     qPrintable(typo));
        }

        void without_a_folder_no_images_are_written(){
            script_host host;

            script_sources sources;
            sources.texts.insert(QStringLiteral("main.js"), QStringLiteral("SceneApi.text('Nowhere');"));
            QVERIFY(!host.evaluate(sources));

            QCOMPARE(host.current_scene().sprites.size(), qsizetype(1));
            QVERIFY(!QFile::exists(QDir(m_generated.path()).filePath(host.current_scene().sprites.at(0).path)));
        }

        void a_typo_in_layer_or_origin_writes_no_image(){
            for(const QString& options : {QStringLiteral("{ layer: 'Backgruond' }"), QStringLiteral("{ origin: 'TopCentre' }")}){
                QTemporaryDir generated;
                script_host host;

                script_sources sources;
                sources.texts.insert(QStringLiteral("main.js"), QStringLiteral("SceneApi.text('Typo', %1);").arg(options));
                sources.generated_folder = generated.path();
                QVERIFY(host.evaluate(sources).has_value());

                QVERIFY2(QDir(generated.path()).isEmpty(), qPrintable(options));
            }
        }

        void a_font_with_every_character_gives_no_warning(){
            script_host host;
            QVERIFY(!run(host, QStringLiteral("SceneApi.text('Hello');\nSceneApi.letters('Hi there');\n")));
            QVERIFY(host.warnings().isEmpty());
        }

        void a_character_no_font_has_is_an_empty_box(){
            // From the last private use area: no font has a shape for it.
            const QString box = QString::fromUcs4(U"\U0010FFFD");
            text_style style;
            style.family = QFontInfo(QFont()).family();

            if(text_block(box, style).gaps().nowhere.isEmpty()){
                QSKIP("a font on this computer has U+10FFFD");
            }

            script_host host;
            QVERIFY(!run(host, QStringLiteral("\nSceneApi.text('a \\u{10FFFD} b');\n")));

            const auto& warnings = host.warnings();
            QCOMPARE(warnings.size(), qsizetype(1));
            QCOMPARE(warnings.at(0).message, QStringLiteral("text(text, options): no installed font has %1; "
                                                            "it shows as an empty box").arg(box));
            QCOMPARE(warnings.at(0).where.line, 2);
            QCOMPARE(warnings.at(0).where.file, QStringLiteral("main.js"));
        }

        void japanese_in_a_latin_font_warns(){
            QString latin;

            for(const QString& family : QFontDatabase::families()){
                const auto systems = QFontDatabase::writingSystems(family);

                if(systems.contains(QFontDatabase::Latin) && !systems.contains(QFontDatabase::Japanese)
                        && !QFontDatabase::isPrivateFamily(family)){
                    latin = family;
                    break;
                }
            }

            if(latin.isEmpty()){
                QSKIP("no Latin-only font on this computer");
            }

            script_host host;
            const auto error = run(host, QStringLiteral("SceneApi.letters('Hello \u4E16\u754C', { font: '%1' });").arg(latin));
            QVERIFY2(!error, error ? qPrintable(error->message) : "");

            // Drawn in a Japanese font if the computer has one, as boxes if not.
            const auto& warnings = host.warnings();
            QCOMPARE(warnings.size(), qsizetype(1));

            const QString message = warnings.at(0).message;
            const QString elsewhere = QStringLiteral("letters(text, options): \"%1\" has no \u4E16, \u754C; "
                                                     "they're drawn in ").arg(latin);
            const QString nowhere = QStringLiteral("letters(text, options): no installed font has \u4E16, \u754C; "
                                                   "they show as empty boxes");
            QVERIFY2(message.startsWith(elsewhere) || message == nowhere, qPrintable(message));
        }

        void a_call_in_a_loop_warns_once(){
            text_style style;
            style.family = QFontInfo(QFont()).family();

            if(text_block(QString::fromUcs4(U"\U0010FF00"), style).gaps().nowhere.isEmpty()){
                QSKIP("a font on this computer has U+10FF00");
            }

            script_host host;
            QVERIFY(!run(host, QStringLiteral(
                    "for (let i = 0; i < 50; i++)\n"
                    "    SceneApi.text(String.fromCodePoint(0x10FF00 + i % 10));\n")));

            const auto& warnings = host.warnings();
            QCOMPARE(warnings.size(), qsizetype(1));
            QVERIFY2(warnings.at(0).message.endsWith(QStringLiteral(" and 2 more; they show as empty boxes")),
                     qPrintable(warnings.at(0).message));
            QCOMPARE(warnings.at(0).where.line, 2);

            // Each run starts without them.
            QVERIFY(!run(host, QStringLiteral("SceneApi.text('Fine');")));
            QVERIFY(host.warnings().isEmpty());
        }
};

// What the .osb, the export and the preview make of text sprites.
class TestTextExport : public QObject{
    Q_OBJECT

    private slots:
        void scale_commands_carry_the_image_scale(){
            scene sc = one_text_sprite();
            sprite& s = sc.sprites[0];
            s.cmds << scale_command(2, 4);

            command vec;
            vec.type = cmd_t::scale_vec;
            vec.t1 = 1000;
            vec.x0 = vec.y0 = vec.x1 = vec.y1 = 2;
            s.cmds << vec;

            loop_group loop;
            loop.cmds << scale_command(1, 3);
            s.loops << loop;

            trigger_group trigger;
            trigger.trigger = QStringLiteral("HitSoundClap");
            trigger.end = 5000;
            trigger.cmds << scale_command(6, 6);
            s.triggers << trigger;

            QCOMPARE(command_lines(sc), QStringList({
                    QStringLiteral(" S,0,0,1000,1,2"),
                    QStringLiteral(" V,0,0,1000,2,2"),      // osu! multiplies V by S: left as is
                    QStringLiteral(" L,0,1"),
                    QStringLiteral("  S,0,0,1000,0.5,1.5"),
                    QStringLiteral(" T,HitSoundClap,0,5000"),
                    QStringLiteral("  S,0,0,1000,3")}));

            // The scene keeps what the script wrote.
            QCOMPARE(s.cmds.at(0).v0, 2.0);
        }

        void text_without_a_scale_gets_one(){
            scene sc = one_text_sprite();
            sc.sprites[0].cmds << fade_command(1500, 3000);

            command vec;
            vec.type = cmd_t::scale_vec;
            vec.t0 = 2000;
            vec.t1 = 2000;
            vec.x0 = vec.x1 = 3;
            vec.y0 = vec.y1 = 1;
            sc.sprites[0].cmds << vec;

            trigger_group trigger;
            trigger.trigger = QStringLiteral("Passing");
            trigger.cmds << scale_command(2, 2);
            sc.sprites[0].triggers << trigger;

            QCOMPARE(command_lines(sc), QStringList({
                    QStringLiteral(" S,0,1500,1500,0.5"),
                    QStringLiteral(" F,0,1500,3000,1"),
                    QStringLiteral(" V,0,2000,2000,3,1"),
                    QStringLiteral(" T,Passing,0,0"),
                    QStringLiteral("  S,0,0,1000,1")}));
        }

        void other_sprites_are_left_alone(){
            scene sc;
            sc.add_sprite(QStringLiteral("sb/star.png"), layer_t::foreground, origin_t::center, 320, 240);
            sc.sprites[0].cmds << fade_command(0, 1000) << scale_command(2, 2);

            QCOMPARE(command_lines(sc), QStringList({
                    QStringLiteral(" F,0,0,1000,1"),
                    QStringLiteral(" S,0,0,1000,2")}));

            // A text sprite without commands never shows: nothing's added.
            QCOMPARE(command_lines(one_text_sprite()), QStringList());
        }

        void the_export_copies_text_images(){
            QTemporaryDir dir;
            const QString project = dir.filePath("project");
            const QString target = dir.filePath("osu/beatmap");
            const QString image = QStringLiteral("sb/text/a-12345678.png");

            QVERIFY(write_file(QDir(project).filePath(QStringLiteral("generated/") + image), "text"));
            QVERIFY(QDir().mkpath(target));

            scene sc = one_text_sprite();
            sc.sprites[0].cmds << fade_command(0, 1000);

            QString error;
            const auto plan = plan_export(sc, target, QStringLiteral("a.osb"), project,
                                          QDir(project).filePath("assets"), QDir(project).filePath("beatmap"), &error);

            QVERIFY2(plan.has_value(), qPrintable(error));
            QVERIFY(plan->missing.isEmpty());
            QCOMPARE(plan->copies.size(), qsizetype(1));
            QCOMPARE(plan->copies.at(0).destination, QDir(target).filePath(image));

            // And it's no missing file.
            QVERIFY(check_assets(sc, asset_folders(project, QDir(project).filePath("beatmap"))).isEmpty());
        }

        void the_preview_shows_images_at_their_scale(){
            scene sc = one_text_sprite();
            sc.sprites[0].cmds << fade_command(0, 1000);

            QPixmap pixmap(40, 40);
            pixmap.fill(Qt::white);
            const QHash<QString, QPixmap> pixmaps{{sc.sprites[0].path, pixmap}};

            QImage canvas(640, 480, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);

            QPainter p(&canvas);
            draw_sprite(p, sc.sprites[0], 500, pixmaps);
            p.end();

            // 20x20 around the centre.
            QCOMPARE(qAlpha(canvas.pixel(320 + 8, 240 + 8)), 255);
            QCOMPARE(qAlpha(canvas.pixel(320 - 9, 240 - 9)), 255);
            QCOMPARE(qAlpha(canvas.pixel(320 + 12, 240)), 0);
            QCOMPARE(qAlpha(canvas.pixel(320, 240 - 12)), 0);
        }
};

COSBY_TEST(TestTextImage)
COSBY_TEST(TestTextFiles)
COSBY_TEST(TestTextSprites)
COSBY_TEST(TestTextExport)
#include "test_text_sprites.moc"
