#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <ArtData.h>

namespace colours
{
const juce::Colour room { 0xff2b2f2c }, bench { 0xff4a4238 }, panel { 0xffacafab }, panelDark { 0xff868a86 },
                   ink { 0xff23241f }, faint { 0xff6d6a5c }, tapeBrown { 0xff5b3a26 }, tapeDark { 0xff3e2718 },
                   steel { 0xffb9bcb8 }, red { 0xffb8372b }, green { 0xff4d7f4a }, amber { 0xffd99a2b }, cream { 0xffefe9d8 };
}

/** The rendered pieces of the equipment, made by art/render.py. Everything that moves or carries words is drawn over them. */
namespace art
{
#define RS_ART(name) inline juce::Image name() { return juce::ImageCache::getFromMemory (artdata::name##_png, artdata::name##_pngSize); }
RS_ART (spools) RS_ART (pack) RS_ART (knobs) RS_ART (key_up) RS_ART (key_down) RS_ART (fader) RS_ART (jack) RS_ART (heads) RS_ART (screw) RS_ART (stand) RS_ART (arm) RS_ART (meter) RS_ART (lampshade)
#undef RS_ART
inline juce::Image plate() { return juce::ImageCache::getFromMemory (artdata::plate_jpg, artdata::plate_jpgSize); }

inline void draw (juce::Graphics& g, const juce::Image& i, juce::Rectangle<float> to, float opacity = 1)
{
    g.setOpacity (opacity); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (i, to, juce::RectanglePlacement::stretchToFit);
}
/** One of the pictures on a sheet, turned a little (clockwise) to make up the difference to the angle wanted. */
inline void drawTurned (juce::Graphics& g, const juce::Image& sheet, int across, int i, double extra, juce::Point<float> c, float width)
{
    const int w = sheet.getWidth() / across; const auto one = sheet.getClippedImage ({ (i % across) * w, (i / across) * w, w, w });
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (one, juce::AffineTransform::translation (-(float) w / 2, -(float) w / 2).rotated ((float) extra).scaled (width / (float) w).translated (c));
}
/** A spool of this radius, turned clockwise by angle. It is alike every 60 degrees, and there are 20 pictures of that turn,
    so the light on it stays still. */
inline void drawSpool (juce::Graphics& g, juce::Point<float> c, float radius, double angle)
{
    constexpr int steps = 20; constexpr double sixth = juce::MathConstants<double>::pi / 3;
    const double at = (angle / sixth - std::floor (angle / sixth)) * steps; const int nearest = juce::roundToInt (at);
    g.setOpacity (1); drawTurned (g, spools(), 5, nearest % steps, (at - nearest) * sixth / steps, c, radius * 2.5f / 0.98f);
}
/** A knob pointing at angle, clockwise from straight up. It has 24 flutes, so ten pictures of one flute's turn show it anywhere;
    the white pointer is drawn on top. */
inline void drawKnob (juce::Graphics& g, juce::Point<float> c, float radius, double angle, float opacity)
{
    constexpr int steps = 10; constexpr double flute = juce::MathConstants<double>::twoPi / 24;
    const double at = (angle / flute - std::floor (angle / flute)) * steps; const int nearest = juce::roundToInt (at);
    g.setOpacity (opacity);
    drawTurned (g, knobs(), 5, nearest % steps, (at - nearest) * flute / steps, c, radius * 2.45f);
    g.setColour (colours::cream.withAlpha (opacity)); g.drawLine ({ c.getPointOnCircumference (radius * 0.57f, (float) angle), c.getPointOnCircumference (radius * 0.99f, (float) angle) }, juce::jmax (2.0f, radius * 0.1f));
}
/** Draws something that seldom changes from a picture of it, made the first time it is wanted at this size.
    paint gets a Graphics whose corner is at 0, 0. JUCE drops pictures that have not been used for a while. */
template <typename F>
void cached (juce::Graphics& g, juce::Rectangle<float> to, const juce::String& what, F&& paint)
{
    if (to.getWidth() < 1 || to.getHeight() < 1) return;
    const float scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::roundToInt (std::ceil (to.getWidth() * scale)), h = juce::roundToInt (std::ceil (to.getHeight() * scale));
    const auto key = (what + "/" + juce::String (w) + "/" + juce::String (h) + "/" + juce::String (scale)).hashCode64();
    auto i = juce::ImageCache::getFromHashCode (key);
    if (! i.isValid())
    {
        i = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        { juce::Graphics p (i); p.addTransform (juce::AffineTransform::scale (scale)); paint (p, to.withZeroOrigin(), i); }
        juce::ImageCache::addImageToCache (i, key);
    }
    g.setOpacity (1); g.drawImage (i, { to.getX(), to.getY(), (float) w / scale, (float) h / scale }, juce::RectanglePlacement::stretchToFit);
}
/** The same, for a picture wanted as pixels. */
template <typename F>
void cached (juce::Image& i, float wide, float high, const juce::String& what, F&& paint)
{
    const int w = juce::jmax (1, juce::roundToInt (wide)), h = juce::jmax (1, juce::roundToInt (high)); const auto key = (what + ":" + juce::String (w) + ":" + juce::String (h)).hashCode64();
    i = juce::ImageCache::getFromHashCode (key);
    if (i.isValid()) return;
    i = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType()); { juce::Graphics p (i); paint (p, i.getBounds().toFloat()); }
    juce::ImageCache::addImageToCache (i, key);
}
/** Colours a picture whose own brightness is about middle, keeping its light and shade. */
inline void tint (juce::Image& i, juce::Colour c, float middle)
{
    juce::Image::BitmapData d (i, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < d.height; ++y) for (int x = 0; x < d.width; ++x)
    {
        const auto was = d.getPixelColour (x, y); const float light = (float) was.getGreen() / middle;
        const auto part = [&] (juce::uint8 v) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt ((float) v * light)); };
        d.setPixelColour (x, y, juce::Colour (part (c.getRed()), part (c.getGreen()), part (c.getBlue()), was.getAlpha()));
    }
}
/** A painted metal panel of any colour, lit like the tape machines. */
inline void panel (juce::Graphics& g, juce::Rectangle<float> to, float corner, juce::Colour c)
{
    cached (g, to, "panel" + c.toString() + "/" + juce::String (corner), [&] (juce::Graphics& p, juce::Rectangle<float> r, juce::Image& whole)
    {
        // The painted plate at a fixed grain, repeated as in a mirror so that it has no joins.
        const auto metal = plate(); const float scale = (float) whole.getWidth() / r.getWidth(); juce::Image tile;
        cached (tile, metal.getWidth() / 2.0f * scale, metal.getHeight() / 2.0f * scale, "metal", [&] (juce::Graphics& f, juce::Rectangle<float> all) { draw (f, metal, all); });
        juce::Image flat (juce::Image::ARGB, whole.getWidth(), whole.getHeight(), true, juce::SoftwareImageType());
        {
            juce::Image::BitmapData from (tile, juce::Image::BitmapData::readOnly), to (flat, juce::Image::BitmapData::writeOnly);
            const auto mirror = [] (int i, int n) { i %= 2 * n; return i < n ? i : 2 * n - 1 - i; };
            for (int y = 0; y < to.height; ++y) for (int x = 0; x < to.width; ++x) to.setPixelColour (x, y, from.getPixelColour (mirror (x, from.width), mirror (y, from.height)));
        }
        tint (flat, c, 175);
        juce::Path edge; edge.addRoundedRectangle (r, corner); p.reduceClipRegion (edge);
        p.drawImage (flat, r, juce::RectanglePlacement::stretchToFit);
        p.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), 0, 0, juce::Colours::black.withAlpha (0.10f), 0, r.getBottom(), false)); p.fillRect (r);
        p.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.55f), 0, 0, juce::Colours::black.withAlpha (0.45f), 0, r.getBottom(), false)); p.drawRoundedRectangle (r.reduced (0.5f), corner, 1);
    });
}
/** A key of any proportions and colour: the picture's corners keep their shape and only its middle is stretched. */
inline void key (juce::Graphics& g, juce::Rectangle<float> to, bool pressed, juce::Colour colour)
{
    cached (g, to, (pressed ? "down" : "up") + colour.toString(), [&] (juce::Graphics& p, juce::Rectangle<float> r, juce::Image& whole)
    {
        const auto picture = pressed ? key_down() : key_up();
        const float w = (float) picture.getWidth(), h = (float) picture.getHeight();
        const auto cap = juce::Rectangle<float> (w * 0.87f, h * 0.81f).withCentre ({ w / 2, h / 2 });                       // without the outer shadow
        const float from = 24, corner = juce::jmin (8.0f, r.getHeight() * 0.28f, r.getWidth() * 0.28f), scale = (float) whole.getWidth() / r.getWidth();
        const auto place = [&] (float at, float size, float start, float length)
        {
            return start + (at < corner ? at / corner * from : at > size - corner ? length - (size - at) / corner * from : from + (at - corner) / (size - 2 * corner) * (length - 2 * from));
        };
        const auto source = picture.convertedToFormat (juce::Image::ARGB);
        juce::Image::BitmapData in (source, juce::Image::BitmapData::readOnly), out (whole, juce::Image::BitmapData::writeOnly);
        // Four samples each way in every pixel, as the corners are drawn much smaller than the picture.
        for (int y = 0; y < out.height; ++y) for (int x = 0; x < out.width; ++x)
        {
            float red = 0, green = 0, blue = 0, alpha = 0;
            for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i)
            {
                const float px = place (((float) x + ((float) i + 0.5f) / 4) / scale, r.getWidth(), cap.getX(), cap.getWidth()), py = place (((float) y + ((float) j + 0.5f) / 4) / scale, r.getHeight(), cap.getY(), cap.getHeight());
                const auto c = in.getPixelColour (juce::jlimit (0, in.width - 1, (int) px), juce::jlimit (0, in.height - 1, (int) py)); const float o = c.getFloatAlpha();
                red += o * c.getFloatRed(); green += o * c.getFloatGreen(); blue += o * c.getFloatBlue(); alpha += o;
            }
            out.setPixelColour (x, y, alpha > 0 ? juce::Colour::fromFloatRGBA (red / alpha, green / alpha, blue / alpha, alpha / 16) : juce::Colour());
        }
        juce::ignoreUnused (p);
        tint (whole, colour, 208);
    });
}
/** An ivory key of a keyboard. No two have quite the same grain; which picks one. */
inline void ivory (juce::Graphics& g, juce::Rectangle<float> to, int which, bool down)
{
    cached (g, to, "ivory" + juce::String (which) + (down ? "down" : "up"), [&] (juce::Graphics& p, juce::Rectangle<float> r, juce::Image&)
    {
        const float w = r.getWidth(), h = r.getHeight(), lip = down ? h * 0.025f : h * 0.07f; juce::Random any (which * 7919 + 3);
        juce::Path shape; shape.addRoundedRectangle (0, -6, w, h + 6, juce::jmin (4.0f, w * 0.08f)); p.reduceClipRegion (shape);
        p.setColour (juce::Colour (0xffb9a986)); p.fillRect (r);                                                              // the front edge, in shade
        juce::Path top; top.addRoundedRectangle (0, -6, w, h + 6 - lip, juce::jmin (4.0f, w * 0.08f));
        {
            juce::Graphics::ScopedSaveState save (p); p.reduceClipRegion (top);
            p.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xffdccfae : 0xffeee4ca), 0, 0, juce::Colour (down ? 0xffeee2c2 : 0xfffbf6e7), 0, h, false)); p.fillRect (r);
            for (int i = 0; i < 26; ++i)                                                                                     // the fine lines along the ivory
            {
                const float x = any.nextFloat() * w, lean = (any.nextFloat() - 0.5f) * w * 0.05f; p.setColour (juce::Colour (0xffa88a52).withAlpha (0.02f + 0.05f * any.nextFloat()));
                juce::Path line; line.startNewSubPath (x, 0); line.quadraticTo (x + lean * 2, h * 0.5f, x + lean, h); p.strokePath (line, juce::PathStrokeType (0.5f + 0.7f * any.nextFloat()));
            }
            const float join = h * 0.64f;                                                                                    // ivory came in two pieces, head and tail
            p.setColour (juce::Colour (0xff8a7448).withAlpha (0.38f)); p.fillRect (0.0f, join, w, 0.7f); p.setColour (juce::Colours::white.withAlpha (0.5f)); p.fillRect (0.0f, join + 0.7f, w, 0.7f);
            p.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (down ? 0.45f : 0.28f), 0, 0, juce::Colours::transparentBlack, 0, h * (down ? 0.22f : 0.12f), false)); p.fillRect (r);
            const float side = down ? 5.0f : 1.5f; const auto shade = juce::Colours::black.withAlpha (down ? 0.35f : 0.18f);    // its neighbours stand above it when it is down
            p.setGradientFill (juce::ColourGradient (shade, 0, 0, shade.withAlpha (0.0f), side, 0, false)); p.fillRect (0.0f, 0.0f, side, h);
            p.setGradientFill (juce::ColourGradient (shade, w, 0, shade.withAlpha (0.0f), w - side, 0, false)); p.fillRect (w - side, 0.0f, side, h);
        }
        p.setColour (juce::Colours::white.withAlpha (down ? 0.35f : 0.8f)); p.drawLine (3, h - lip - 0.6f, w - 3, h - lip - 0.6f, 1);
    });
}
/** An ebony key: a block with sloping sides, standing on the ivories. One with no circuit behind it is dull. */
inline void ebony (juce::Graphics& g, juce::Rectangle<float> key, int which, bool down, bool works)
{
    const float drop = key.getWidth() * (down ? 0.10f : 0.24f); const auto to = key.withRight (key.getRight() + drop).withBottom (key.getBottom() + drop);
    cached (g, to, "ebony" + juce::String (which) + (down ? "down" : "up") + (works ? "" : "dull"), [&] (juce::Graphics& p, juce::Rectangle<float> all, juce::Image&)
    {
        const auto r = all.withTrimmedRight (drop).withTrimmedBottom (drop); const float w = r.getWidth(), h = r.getHeight(); juce::Random any (which * 6007 + 11);
        for (int i = 24; i > 0; --i) { p.setColour (juce::Colours::black.withAlpha (0.024f)); p.fillRoundedRectangle (r.withTrimmedLeft (2).translated (drop * (float) i / 24, 0).withBottom (h + drop * (float) i / 24), 3); }
        const auto shade = [works] (juce::uint32 c) { const juce::Colour k (c); return works ? k : k.interpolatedWith (juce::Colour (0xff8f8a7c), 0.62f); };
        juce::Path body; body.addRoundedRectangle (0, -4, w, h + 4, 2.5f);
        p.setGradientFill (juce::ColourGradient (shade (0xff3a3532), 0, 0, shade (0xff0b0908), w, 0, false)); p.fillPath (body);    // the sides, light from the left
        const float in = w * 0.13f, front = h * (down ? 0.07f : 0.15f);
        juce::Path slope; slope.addQuadrilateral (in, h - front, w - in, h - front, w - 1.5f, h - 1, 1.5f, h - 1);
        p.setGradientFill (juce::ColourGradient (shade (0xff5a534e), 0, h - front, shade (0xff14110f), 0, h, false)); p.fillPath (slope);
        const auto face = juce::Rectangle<float> (in, -4, w - 2 * in, h - front + 4); juce::Path top; top.addRoundedRectangle (face, 2);
        juce::Graphics::ScopedSaveState save (p); p.reduceClipRegion (top);
        p.setGradientFill (juce::ColourGradient (shade (0xff1a1614), 0, 0, shade (0xff332c28), 0, h, false)); p.fillRect (face);
        for (int i = 0; i < 12; ++i) { const float x = in + any.nextFloat() * face.getWidth(); p.setColour (juce::Colour (0xff8a6a50).withAlpha (0.05f + 0.13f * any.nextFloat())); p.drawLine (x, 0, x + any.nextFloat() - 0.5f, h, 0.6f); }
        juce::ColourGradient sheen (juce::Colours::transparentWhite, in, 0, juce::Colours::transparentWhite, in + face.getWidth() * 0.6f, 0, false); sheen.addColour (0.5, juce::Colours::white.withAlpha (works ? down ? 0.14f : 0.26f : 0.08f));
        p.setGradientFill (sheen); p.fillRect (face.withTrimmedTop (4 + h * 0.06f));
        p.setColour (juce::Colours::white.withAlpha (works ? 0.35f : 0.15f)); p.drawLine (in + 1, h - front - 0.6f, w - in - 1, h - front - 0.6f, 1);
        p.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.5f), 0, 0, juce::Colours::transparentBlack, 0, h * 0.15f, false)); p.fillRect (face);
    });
}
}
