#include "PluginEditor.h"
#include "NineHandsStatusText.h"
#include "BinaryData.h"

using namespace juce;
using namespace QmixUi;
using QmixMenu::fnt;

//==============================================================================
//  Couleurs
//==============================================================================
namespace
{
    #define cBg        (QmixUi::theme().bg)
    #define cGrid      (QmixUi::theme().grid)
    #define cGridMajor (QmixUi::theme().gridMajor)
    #define cLabel     (QmixUi::theme().label)
    #define cText      (QmixUi::theme().text)
    #define cDim       (QmixUi::theme().dim)
    #define cAccent    (QmixUi::theme().accent)
    #define cFace      (QmixUi::theme().face)

    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }

    String hzStr (double f)
    {
        if (f >= 10000.0) return String (f / 1000.0, 1) + " kHz";
        if (f >= 1000.0)  return String (f / 1000.0, 2) + " kHz";
        if (f >= 100.0)   return String ((int) std::round (f)) + " Hz";
        return String (f, 1) + " Hz";
    }
    String dbStr (double d) { return (d > 0.0049 ? "+" : "") + String (d, std::abs (d) < 10.0 ? 2 : 1) + " dB"; }
    String qStr (double q)  { return "Q " + String (q, q < 10.0 ? 2 : 1); }

    // lumière d'ambiance de la façade : source sur la diagonale haut gauche (45°)
    void paintFacade (Graphics& g, Rectangle<float> r, bool overImage)
    {
        if (! overImage) { g.setColour (cBg); g.fillRect (r); }
        const float d = r.getWidth() + r.getHeight();
        ColourGradient lit (Colours::white.withAlpha (0.045f), r.getX(), r.getY(),
                            Colours::black.withAlpha (0.12f), r.getX() + d * 0.5f, r.getY() + d * 0.5f, false);
        g.setGradientFill (lit);
        g.fillRect (r);
        // léger reflet satiné, bande perpendiculaire à la lumière (x + y = cte)
        const float c = d * 0.36f;
        ColourGradient sat (Colours::transparentWhite, r.getX() + c * 0.5f - d * 0.08f, r.getY() + c * 0.5f - d * 0.08f,
                            Colours::transparentWhite, r.getX() + c * 0.5f + d * 0.08f, r.getY() + c * 0.5f + d * 0.08f, false);
        sat.addColour (0.5, Colours::white.withAlpha (0.03f));
        g.setGradientFill (sat);
        g.fillRect (r);
    }
}

static const QmixUi::Theme kThemes[] = {
    { "Graphite",
      Colour (0xff0c0f13), Colour (0xff080a0e), Colour (0xff040507), Colour (0xff161b22), Colour (0xff1f2630), Colour (0xff5d6675), Colour (0xffe9eef4), Colour (0xff8d96a4), Colour (0xff4fc3f7),
      Colour (0xff050608), Colour (0xff2a313b), Colour (0xf0151a21), Colour (0xf00b0e12), Colour (0xff2a313b), Colour (0xff0a0d10), Colour (0xff2a313b),
      Colour (0xffeaf4ff), Colour (0xff2f6f93), Colour (0xff12303f), Colour (0xff8cc6e6), Colour (0xff7d8796),
      Colour (0xff4a525d), Colour (0xff181c22), Colour (0xff3b424c), Colour (0xff12161b), Colour (0xff1d232c), Colour (0xfff4f7fb), Colour (0xff0a0c10),
      Colour (0xffe9eef4), Colour (0xff8d96a4), Colour (0xff07090c), Colour (0xff252b34),
      false, false,
      { 0xffff5a5f, 0xffff9f43, 0xfffeca57, 0xffa3e048, 0xff2ed573, 0xff1dd1a1, 0xff4fc3f7, 0xff5f8cff, 0xff8a6cff, 0xffc56cf0, 0xffff6bcb, 0xffff7f9f } },
};
static int gTheme = 0;
const QmixUi::Theme& QmixUi::theme() { return kThemes[gTheme]; }
void QmixUi::setTheme (int i) { gTheme = jlimit (0, numThemes() - 1, i); }
int QmixUi::numThemes() { return (int) (sizeof (kThemes) / sizeof (kThemes[0])); }

Colour QmixUi::bandColour (int b) { return Colour (theme().palette[(b * 5) % 12]); }

//==============================================================================
//  Potard
//==============================================================================
Knob::Knob (QmixEditor& e, String l) : label (std::move (l)), ed (e) 
{
    ed.pills.add (this, [this] { return pill(); }, [this] { return ed.font (1, pillFont()); });
}

Knob::~Knob() { ed.pills.remove (this); }

void Knob::attach (RangedAudioParameter* p, Colour c, bool bip)
{
    if (p == param && att != nullptr) { colour = c; bipolar = bip; repaint(); return; }
    att.reset();
    param = p; colour = c; bipolar = bip;
    if (p == nullptr) return;
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v) { norm = param->convertTo0to1 (v); repaint(); });
    att->sendInitialUpdate();
    shownAngle = prevAngle = angleOf (norm);
}

void Knob::detach() { att.reset(); param = nullptr; }

float Knob::angleOf (float v) const { return MathConstants<float>::pi * (-0.75f + 1.5f * v); }

Point<float> Knob::centre() const
{
    const float s = ed.sc();
    const float d = jmin ((float) getWidth(), (float) getHeight() - 13.0f * s);
    return { getWidth() * 0.5f, d * 0.5f + (1.0f - ringScale) * d * 0.25f };
}

float Knob::ringRadius() const
{
    const float s = ed.sc();
    const float d = jmin ((float) getWidth(), (float) getHeight() - 13.0f * s);
    return (d * 0.5f - jmax (2.0f * s, d * 0.04f) - 1.0f * s) * ringScale;
}

String Knob::valueText() const
{
    if (param == nullptr) return {};
    return format ? format (param->convertFrom0to1 (norm)) : param->getCurrentValueAsText();
}

void Knob::touchPill() { lastActive = Time::getMillisecondCounterHiRes() * 0.001; }

float Knob::pillAlpha() const
{
    // visible pendant le réglage, puis s'efface en fondu ; revient au clic ou dès que la valeur bouge
   #ifdef NHRACK_SHOW_PILLS
    return 1.0f;                 // outil de captures : pastilles toujours visibles
   #endif
    const double idle = Time::getMillisecondCounterHiRes() * 0.001 - lastActive;
    return (float) jlimit (0.0, 1.0, 1.0 - (idle - 2.5) / 0.35);
}

void Knob::tick()
{
    if (std::abs (norm - lastNorm) > 1.0e-6f) { if (lastNorm >= 0.0f) touchPill(); lastNorm = norm; }
    shownAngle = angleOf (norm);
    if (std::abs (shownAngle - prevAngle) > 1.0e-5f) { prevAngle = shownAngle; repaint(); }       // toujours net : aucun flou de mouvement
    // face d'alu anodisé précalculée à la résolution physique de l'écran (jamais dans paint)
    const int px = jmax (8, (int) std::ceil (2.0f * nhrack::faceRadius (ringRadius()) * Component::getApproximateScaleFactorForComponent (this)));
    if (px != facePx) { facePx = px; face = nhrack::makeAnodisedFace (px); repaint(); }
}

void Knob::paint (Graphics& g)
{
    const float s = ed.sc();
    const bool en = enabledLook;
    nhrack::Look k;
    k.c = centre(); k.ring = ringRadius(); k.angle = shownAngle;
    k.a0 = angleOf (0.0f); k.a1 = angleOf (1.0f); k.from = bipolar ? 0.0f : k.a0;
    k.s = s; k.glow = ed.glow(); k.alpha = en ? 1.0f : 0.35f;
    k.colour = colour; k.face = &face;
    nhrack::paintKnob (g, k);
    // nom sous le potard (la valeur est dans la pastille au bout de l'anneau)
    g.setFont (ed.font (2, 8.6f * s).withExtraKerningFactor (0.14f));
    g.setColour ((onFacade ? theme().facadeDim : cDim).withMultipliedAlpha (k.alpha));
    g.drawText (label, labelBox(), Justification::centred, false);
}

Rectangle<float> Knob::labelBox() const
{
    const float s = ed.sc();
    const float ly = jmin ((float) getHeight() - 12.0f * s, centre().y + ringRadius() + 7.0f * s);
    return Rectangle<float> (-20.0f * s, ly, (float) getWidth() + 40.0f * s, 11.0f * s);
}

float Knob::pillFont() const
{
    const float s = ed.sc();
    return jlimit (valueFont, valueFont * 1.35f, ringRadius() / s * 0.19f) * s;
}

nhrack::PillOverlay::Pill Knob::pill() const
{
    nhrack::PillOverlay::Pill p;
    if (param == nullptr) return p;
    const float s = ed.sc();
    p.text = valueText();
    const Font f = ed.font (1, pillFont());
    p.r = nhrack::pillRect (centre(), ringRadius(), angleOf (norm), p.text, f, s);
    { const float rr = ringRadius() * 0.92f; p.ringBox = Rectangle<float> (rr * 2, rr * 2).withCentre (centre()); }
    {
        const auto lb = labelBox();
        const float lw = GlyphArrangement::getStringWidth (ed.font (2, 8.6f * s).withExtraKerningFactor (0.14f), label) + 4.0f * s;
        if (lw > 5.0f * s) p.labelBox = Rectangle<float> (lw, 9.0f * s).withCentre ({ lb.getCentreX(), lb.getY() + 5.5f * s });
    }
    p.c = centre(); p.ring = ringRadius(); p.angle = angleOf (norm); p.gap = 3.5f * s;
    p.colour = colour;
    p.alpha = pillAlpha() * (((enabledLook)) ? 1.0f : 0.35f);
    p.visible = p.alpha > 0.001f;
    return p;
}

void Knob::mouseDown (const MouseEvent& e)
{
    touchPill();
    if (param == nullptr) return;
    if (e.mods.isPopupMenu()) { ed.showParamMidiMenu (param, param->getName (64)); return; }
    dragging = true; dragStart = norm;
    att->beginGesture();
    e.source.enableUnboundedMouseMovement (true);
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging || param == nullptr) return;
    const float k = e.mods.isShiftDown() ? 0.0008f : 0.0045f;
    const float v = jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() * k / jmax (0.6f, ed.sc()));
    if (onAdjust && std::abs (v - dragStart) > 0.002f) onAdjust();
    att->setValueAsPartOfGesture (param->convertFrom0to1 (v));
}

void Knob::mouseUp (const MouseEvent& e)
{
    touchPill();
    if (! dragging) return;
    dragging = false;
    att->endGesture();
    e.source.enableUnboundedMouseMovement (false);
}

void Knob::mouseDoubleClick (const MouseEvent&)
{
    touchPill();
    if (param == nullptr) return;
    att->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
    if (onReset) { onReset(); repaint(); }
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    touchPill();
    if (param == nullptr) return;
    if (onAdjust) onAdjust();
    const float step = (e.mods.isShiftDown() ? 0.01f : 0.05f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * jmin (1.0f, std::abs (w.deltaY) * 4.0f);
    att->setValueAsCompleteGesture (param->convertFrom0to1 (jlimit (0.0f, 1.0f, norm + step)));
}

//==============================================================================
//  Panneau de la bande sélectionnée
//==============================================================================
BandPanel::BandPanel (QmixEditor& e) : freq (e, "FREQ"), gain (e, "GAIN"), q (e, "Q"), thresh (e, "THRESHOLD"), range (e, "RANGE"),
    attack (e, "ATTACK"), release (e, "RELEASE"), density (e, "DENSITY"), scLow (e, "SC LOW"), scHigh (e, "SC HIGH"), ed (e)
{
    for (auto* k : knobs()) addAndMakeVisible (k);
    freq.format   = [] (float v) { return hzStr (v); };
    gain.format   = [] (float v) { return dbStr (v); };
    q.format      = [] (float v) { return String (v, v < 10.0f ? 2 : 1); };
    // seuil : AUTO tant que Dynamics Auto est en service ; tourner le potard passe en manuel, double-clic : retour à AUTO
    auto isAuto = [this] { return current >= 0 && ed.proc.bandParam[current].dynauto->load() < 0.5f; };
    thresh.format = [isAuto] (float v) { return isAuto() || qmix::threshIsAuto (v) ? String ("AUTO") : String (qmix::threshDbFromPos (v), 1) + " dB"; };
    thresh.onAdjust = [this, isAuto] { if (isAuto()) ed.proc.setBandParam (current, "dynauto", 1.0f); };
    thresh.onReset  = [this] { if (current >= 0) ed.proc.setBandParam (current, "dynauto", 0.0f); };
    range.format  = [] (float v) { return dbStr (v); };
    // attaque et retour : automatiques avec le seuil ; tourner un potard passe en manuel
    auto pct = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    for (auto* k : { &attack, &release })
    {
        k->format = [isAuto, pct] (float v) { return isAuto() ? String ("AUTO") : pct (v); };
        k->onAdjust = thresh.onAdjust;
    }
    density.format = pct;
    scLow.format = scHigh.format = [] (float v) { return hzStr (v); };
    // toucher un des deux bords passe le filtre du side chain en réglage libre
    scLow.onAdjust = scHigh.onAdjust = [this]
    {
        const auto& bp = ed.proc.bandParam[current >= 0 ? current : 0];
        if (current >= 0 && (bp.scFilt->load() < 0.5f || bp.dynauto->load() < 0.5f)) { ed.proc.setBandParam (current, "dynauto", 1.0f); ed.proc.setBandParam (current, "scfilt", 1.0f); repaint(); }
    };
}

// filtre libre et écoute du side chain : ils demandent un seuil manuel, comme l'attaque et le retour
void QmixEditor::toggleManual (int band, const char* what)
{
    const bool manual = proc.bandParam[band].dynauto->load() > 0.5f;
    const bool on = proc.apvts.getRawParameterValue (QmixProcessor::bandId (band, what))->load() > 0.5f;
    if (! manual) proc.setBandParam (band, "dynauto", 1.0f);
    proc.setBandParam (band, what, on && manual ? 0.0f : 1.0f);
    panel.repaint();
}

void BandPanel::toggle (const char* what)
{
    if (auto* p = ed.proc.apvts.getParameter (QmixProcessor::bandId (current, what))) ed.proc.setBandParam (current, what, p->getValue() > 0.5f ? 0.0f : 1.0f);
    repaint();
}

bool BandPanel::dynShown() const
{
    if (current < 0) return false;
    const auto v = ed.proc.bandValues (current);
    // RANGE à 0 : bande statique ; les réglages dynamiques restent affichés tant qu'on y touche
    return qmix::dynActive (v.dyn, v.type, v.range) || (v.dyn && qmix::canBeDynamic (v.type) && layoutDyn);
}

void BandPanel::setBand (int b)
{
    current = b;
    layoutDyn = false;
    if (b < 0) { for (auto* k : knobs()) k->detach(); setVisible (false); return; }
    auto& ap = ed.proc.apvts;
    const auto c = bandColour (b);
    freq.attach   (ap.getParameter (QmixProcessor::bandId (b, "freq")), c, false);
    gain.attach   (ap.getParameter (QmixProcessor::bandId (b, "gain")), c, true);
    q.attach      (ap.getParameter (QmixProcessor::bandId (b, "q")), c, false);
    thresh.attach (ap.getParameter (QmixProcessor::bandId (b, "thresh")), c, false);
    range.attach  (ap.getParameter (QmixProcessor::bandId (b, "range")), c, true);
    attack.attach  (ap.getParameter (QmixProcessor::bandId (b, "attack")), c, false);
    release.attach (ap.getParameter (QmixProcessor::bandId (b, "release")), c, false);
    density.attach (ap.getParameter (QmixProcessor::bandId (b, "specdens")), c, false);
    scLow.attach   (ap.getParameter (QmixProcessor::bandId (b, "sclow")), c, false);
    scHigh.attach  (ap.getParameter (QmixProcessor::bandId (b, "schigh")), c, false);
    setVisible (true);
    resized();
    repaint();
}

void BandPanel::resized()
{
    const float s = ed.sc();
    layoutDyn = dynShown();
    const int kw = (int) (78 * s), kh = (int) (72 * s);
    int i = 0;
    for (auto* k : knobs())
    {
        const bool show = i < 3 || (layoutDyn && (i < 5 || expertShown()));
        k->setVisible (show);
        k->setBounds ((int) ((158 + 86 * (i % 5)) * s), (int) ((i < 5 ? 8 : 92) * s), kw, kh);
        ++i;
    }
}

void BandPanel::tick()
{
    if (current < 0) return;
    const auto v = ed.proc.bandValues (current);
    const bool g = qmix::hasGain (v.type);
    if (gain.enabledLook != g) { gain.enabledLook = g; gain.repaint(); }
    const bool hq = qmix::hasQ (v.type);
    if (q.enabledLook != hq) { q.enabledLook = hq; q.repaint(); }
    const auto& bp = ed.proc.bandParam[current];
    auto look = [] (Knob& k, bool on) { if (k.enabledLook != on) { k.enabledLook = on; k.repaint(); } };
    look (density, bp.spec->load() > 0.5f);
    const bool manual = bp.dynauto->load() > 0.5f;                                          // Dynamics Auto : attaque, retour et écoute sont ceux de la bande
    const bool freeSc = manual && bp.scFilt->load() > 0.5f && bp.spec->load() < 0.5f;       // Spectral écoute toujours toute la bande
    look (scLow, freeSc); look (scHigh, freeSc);
    for (auto* k : knobs()) if (k->isVisible()) k->tick();
}

void BandPanel::paint (Graphics& g)
{
    if (current < 0) return;
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto v = ed.proc.bandValues (current);
    const auto c = bandColour (current);
    // fond : verre fumé
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (2.0f * s, 3.0f * s), 12.0f * s);
    ColourGradient bg (theme().panelTop, r.getX(), r.getY(), theme().panelBottom, r.getRight(), r.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (r, 12.0f * s);
    g.setColour (theme().panelBorder);
    g.drawRoundedRectangle (r, 12.0f * s, 1.0f);
    g.setColour (Colours::white.withAlpha (0.05f));
    g.drawLine (r.getX() + 12 * s, r.getY() + 1.0f, r.getRight() - 12 * s, r.getY() + 1.0f, 1.0f);

    // en-tête : pastille + numéro
    const float x0 = r.getX() + 14.0f * s;
    g.setColour (c.withAlpha (0.25f * ed.glow()));
    g.fillEllipse (Rectangle<float> (16.0f * s, 16.0f * s).withCentre ({ x0 + 5.0f * s, r.getY() + 18.0f * s }));
    g.setColour (v.on ? c : c.withSaturation (0.0f).darker (0.4f));
    g.fillEllipse (Rectangle<float> (9.0f * s, 9.0f * s).withCentre ({ x0 + 5.0f * s, r.getY() + 18.0f * s }));
    g.setColour (cText);
    g.setFont (ed.font (2, 13.0f * s));
    g.drawText ("BAND " + String (current + 1), Rectangle<float> (x0 + 16.0f * s, r.getY() + 9.0f * s, 90.0f * s, 18.0f * s), Justification::centredLeft, false);

    auto chip = [&] (Rectangle<float> b, const String& t, bool active, bool hl)      // bouton plein, sans cadre
    {
        g.setColour (hl ? c.withAlpha (0.34f) : theme().chipBg.brighter (0.10f));
        g.fillRoundedRectangle (b, 5.0f * s);
        g.setColour (active ? cText : cDim.withAlpha (0.5f));
        g.setFont (ed.font (1, 10.5f * s));
        g.drawFittedText (t, b.toNearestInt(), Justification::centred, 1, 0.8f);
    };
    rType  = { x0, r.getY() + 32.0f * s, 128.0f * s, 20.0f * s };
    rSlope = { x0, r.getY() + 56.0f * s, 40.0f * s, 20.0f * s };
    rPlace = { x0 + 43.0f * s, r.getY() + 56.0f * s, 42.0f * s, 20.0f * s };
    rDyn   = { x0 + 88.0f * s, r.getY() + 56.0f * s, 40.0f * s, 20.0f * s };
    chip (rType, String(), true, true);
    {
        // forme de la bande : petite courbe + nom
        const auto ir = Rectangle<float> (16.0f * s, 16.0f * s).withCentre ({ rType.getX() + 13.0f * s, rType.getCentreY() });
        QmixMenu::drawIco (g, QmixMenu::shapeIco (v.type), ir, c);
        g.setColour (cText);
        g.setFont (ed.font (1, 10.5f * s));
        g.drawFittedText (String (qmix::typeShort (v.type)) + "  " + String::charToString (0x25BE),
                          rType.withTrimmedLeft (24.0f * s).toNearestInt(), Justification::centred, 1, 0.8f);
    }
    chip (rSlope, qmix::hasSlope (v.type) ? ed.slopeShort (current) : String ("--"), qmix::hasSlope (v.type), false);
    {
        const int sp = (int) ed.proc.bandParam[current].speakers->load();
        const bool some = ed.proc.channelCount() > 2 && sp != 0;                            // surround : enceintes choisies
        chip (rPlace, some ? String (qmix::speakerChoice (sp).brief) + (v.place != 0 ? " " + String (qmix::placementShort (v.place)) : String()) : String (qmix::placementName (v.place)), true, v.place != 0 || some);
    }
    chip (rDyn, "DYN", qmix::canBeDynamic (v.type), dynShown());

    // séparateur entre les réglages statiques et dynamiques
    if (layoutDyn)
    {
        const float xs = (158 + 86 * 3 - 4) * s;
        g.setColour (theme().panelBorder);
        g.fillRect (Rectangle<float> (xs, r.getY() + 14 * s, 1.0f, 60 * s));
    }

    // seconde rangée : spectral et side chain
    rSpec = rTilt = rExt = rFree = rListen = rMore = {};
    if (expertShown())
    {
        const auto& bp = ed.proc.bandParam[current];
        const float y = r.getY() + 92.0f * s;
        g.setColour (theme().panelBorder);
        g.fillRect (Rectangle<float> (r.getX() + 14 * s, y - 5.0f * s, r.getWidth() - 28 * s, 1.0f));
        rSpec   = { x0, y + 8.0f * s, 84.0f * s, 20.0f * s };
        rTilt   = { x0 + 88.0f * s, y + 8.0f * s, 40.0f * s, 20.0f * s };
        rExt    = { x0, y + 34.0f * s, 52.0f * s, 20.0f * s };
        rFree   = { x0 + 56.0f * s, y + 34.0f * s, 42.0f * s, 20.0f * s };
        rListen = { x0 + 102.0f * s, y + 34.0f * s, 26.0f * s, 20.0f * s };
        const bool spec = bp.spec->load() > 0.5f, ext = bp.scExt->load() > 0.5f, fr = bp.scFilt->load() > 0.5f, aud = bp.scAud->load() > 0.5f;
        chip (rSpec, "SPECTRAL", true, spec);
        chip (rTilt, "TILT", spec, spec && bp.tilt->load() > 0.5f);
        chip (rExt, ext ? "SC EXT" : "SC INT", true, ext);
        const bool manual = bp.dynauto->load() > 0.5f, free = fr && manual && ! spec;
        chip (rFree, free ? "FREE" : "BAND", ! spec, free);
        chip (rListen, String(), true, aud && manual);
        QmixMenu::drawIco (g, QmixMenu::icoListen, Rectangle<float> (13.0f * s, 13.0f * s).withCentre (rListen.getCentre()), aud && manual ? cText : cDim);
    }

    // marche / arrêt et suppression (colonne de droite)
    const float xr = r.getRight() - 26.0f * s;
    rOn  = Rectangle<float> (22.0f * s, 22.0f * s).withCentre ({ xr, r.getY() + (layoutDyn ? 20.0f : 24.0f) * s });
    rDel = Rectangle<float> (22.0f * s, 22.0f * s).withCentre ({ xr, r.getY() + (layoutDyn ? 46.0f : 58.0f) * s });
    if (layoutDyn)                                                                          // déplie / replie la seconde rangée
    {
        rMore = Rectangle<float> (22.0f * s, 18.0f * s).withCentre ({ xr, r.getY() + 70.0f * s });
        Path ch; const auto m = rMore.getCentre(); const float d = expert ? -1.0f : 1.0f;
        ch.startNewSubPath (m.x - 5.0f * s, m.y - d * 2.5f * s); ch.lineTo (m.x, m.y + d * 2.5f * s); ch.lineTo (m.x + 5.0f * s, m.y - d * 2.5f * s);
        g.setColour (expert ? c : cDim);
        g.strokePath (ch, PathStrokeType (1.7f * s, PathStrokeType::curved, PathStrokeType::rounded));
    }
    if (v.on)
    {
        g.setColour (c.withAlpha (0.22f * ed.glow()));
        g.fillEllipse (rOn.expanded (3.0f * s));
    }
    QmixMenu::drawIco (g, QmixMenu::icoBypass, rOn.reduced (3.0f * s), v.on ? c : cDim);
    QmixMenu::drawIco (g, QmixMenu::icoClear, rDel.reduced (5.0f * s), cDim);
}

void BandPanel::mouseDown (const MouseEvent& e)
{
    if (current < 0) return;
    const auto p = e.position;
    const auto v = ed.proc.bandValues (current);
    if (e.mods.isPopupMenu()) { ed.showBandMenu (current); return; }
    if (rType.contains (p))  ed.showTypeMenu (current);
    else if (rSlope.contains (p) && qmix::hasSlope (v.type)) ed.showSlopeMenu (current);
    else if (rPlace.contains (p)) ed.showPlaceMenu (current);
    else if (rDyn.contains (p) && qmix::canBeDynamic (v.type)) { ed.toggleDynamic (current, dynShown()); resized(); }
    else if (rMore.contains (p)) { expert = ! expert; ed.resized(); ed.display.repaint(); }
    else if (rSpec.contains (p))   toggle ("spec");
    else if (rTilt.contains (p))   toggle ("spectilt");
    else if (rExt.contains (p))    toggle ("scext");
    else if (rFree.contains (p) && ed.proc.bandParam[current].spec->load() < 0.5f) ed.toggleManual (current, "scfilt");
    else if (rListen.contains (p)) ed.toggleManual (current, "scaud");
    else if (rOn.contains (p))  ed.proc.setBandParam (current, "on", v.on ? 0.0f : 1.0f);
    else if (rDel.contains (p)) { ed.proc.deleteBand (current); ed.selectBand (-1); }
}

void BandPanel::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (current < 0) return;
    const auto v = ed.proc.bandValues (current);
    if (rSlope.contains (e.position) && qmix::hasSlope (v.type))
    {
        const float step = (e.mods.isShiftDown() ? 0.002f : 0.01f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
        ed.proc.setBandParam (current, "slope", jlimit (0.0f, 1.0f, v.slopePos + step));
        ed.showStatus ("BAND " + String (current + 1) + "  SLOPE  " + ed.slopeText (current).toUpperCase());
        repaint();
    }
}

//==============================================================================
//  Affichage
//==============================================================================
Display::Display (QmixEditor& e) : ed (e)
{
    freqs.resize (kPts);
    for (int i = 0; i < kPts; ++i) freqs[(size_t) i] = (float) (10.0 * std::pow (3000.0, (double) i / (kPts - 1)));
    for (auto& v : bandDb) v.assign (kPts, 0.0f);
    for (auto& v : rangeDb) v.assign (kPts, 0.0f);
    sumDb.assign (kPts, 0.0f);
    ringPost.assign (kFftSize, 0.0f); ringPre.assign (kFftSize, 0.0f);
    fftBuf.assign (kFftSize * 2, 0.0f); scratch.assign (4096, 0.0f);
    specPost.assign (kPts, -120.0f); specPre.assign (kPts, -120.0f);
    setOpaque (true);
}

Rectangle<float> Display::plot() const
{
    const float s = ed.sc();
    return getLocalBounds().toFloat().withTrimmedRight (30.0f * s).withTrimmedBottom (18.0f * s).withTrimmedTop (4.0f * s);
}

float Display::xOf (double hz) const { const auto p = plot(); return p.getX() + p.getWidth() * (float) (std::log (hz / 10.0) / std::log (3000.0)); }
double Display::hzAt (float x) const { const auto p = plot(); return 10.0 * std::pow (3000.0, (double) ((x - p.getX()) / p.getWidth())); }
float Display::yOf (double db) const { const auto p = plot(); const double R = ed.rangeDb() * 1.1; return p.getCentreY() - (float) (db / R) * p.getHeight() * 0.5f; }
double Display::dbAt (float y) const { const auto p = plot(); const double R = ed.rangeDb() * 1.1; return (double) (p.getCentreY() - y) / (p.getHeight() * 0.5) * R; }

void Display::resized() {}

void Display::rebuildCurves()
{
    const double fs = ed.proc.currentRate.load();
    const double scale = ed.proc.scaleParam->load() * 0.01;
    const int mode = ed.proc.phaseMode.load();
    std::fill (sumDb.begin(), sumDb.end(), 0.0f);
    auto curve = [&] (const QmixProcessor::BandValues& v, double gainDb, bool dynBand, std::vector<float>& out)
    {
        // phase linéaire, Natural et bandes spectrales : module analogique exact ; sinon : moteur du mode
        ignoreUnused (dynBand);
        if (mode == qmix::linearPhase || mode == qmix::naturalPhase || (v.spectral && v.dyn))
        {
            const auto d = qmix::designAnalog (v.type, v.freq, gainDb, v.q, v.slope);
            for (int i = 0; i < kPts; ++i) out[(size_t) i] = (float) qmix::analogDb (d, freqs[(size_t) i]);
            return;
        }
        const int flav = (mode == qmix::analog) ? ed.proc.analogFlavour.load() : (int) qmix::flavourClean;
        const auto des = qmix::design (v.type, v.freq, gainDb, v.q, v.slope, fs, mode == qmix::zeroLatency ? qmix::zeroLatency : qmix::analog, nullptr, false, flav);
        for (int i = 0; i < kPts; ++i)
        {
            const double f = freqs[(size_t) i];
            out[(size_t) i] = f < fs * 0.5 ? (float) qmix::responseDb (des, f, fs) : out[(size_t) jmax (0, i - 1)];
        }
    };
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const auto v = ed.proc.bandValues (b);
        isDyn[(size_t) b] = false;
        if (! v.used) continue;
        const bool dynBand = qmix::dynActive (v.dyn, v.type, v.range) && ed.proc.dynamicsAvailable();
        isDyn[(size_t) b] = dynBand;
        const bool zones = dynBand && v.spectral;                                     // bande spectrale : son gain zone par zone
        const double live = v.gain * scale + (dynBand && v.on && ! zones ? (double) ed.proc.dynDb[b].load() : 0.0);
        curve (v, live, dynBand, bandDb[(size_t) b]);
        if (dynBand) curve (v, jlimit (-30.0, 30.0, (double) v.gain + v.range) * scale, true, rangeDb[(size_t) b]);
        const auto& view = ed.proc.zoneView[b];
        if (const int count = view.count.load(); zones && v.on && count > 0)
        {
            const double lo = view.low.load(), hi = view.high.load(), step = std::log (hi / lo) / count, most = jlimit (-30.0, 30.0, (double) v.gain + v.range) - v.gain;
            const auto shape = qmix::designAnalog (v.type, v.freq, most, v.q, v.slope);
            for (int i = 0; i < kPts; ++i)
            {
                const double f = freqs[(size_t) i];
                if (f <= lo || f >= hi || std::abs (most) < 0.01) continue;
                // entre deux zones : passage adouci, pour l'œil seulement
                const double at = std::log (f / lo) / step - 0.5; const int z = (int) std::floor (at);
                auto zone = [&] (int k) { return (double) view.gain[jlimit (0, count - 1, k)].load(); };
                const double t = at - z, m = zone (z) + (t * t * (3.0 - 2.0 * t)) * (zone (z + 1) - zone (z));
                const double d = qmix::analogDb (shape, f) / most, g = most < 0.0 ? m : 1.0 / m;          // m : amplitude ; g : baisse équivalente
                const double drop = 1.0 + std::abs (d) * (g - 1.0);
                bandDb[(size_t) b][(size_t) i] += (float) (((d >= 0.0) == (most < 0.0) ? 20.0 : -20.0) * std::log10 (jmax (1.0e-4, drop)));
            }
        }
        if (v.on) for (int i = 0; i < kPts; ++i) sumDb[(size_t) i] += bandDb[(size_t) b][(size_t) i];
    }
    repaint();
}

void Display::analyse (std::vector<float>& ring, int ringPos, std::vector<float>& spec, bool fast)
{
    for (int i = 0; i < kFftSize; ++i) fftBuf[(size_t) i] = ring[(size_t) ((ringPos + i) % kFftSize)];
    std::fill (fftBuf.begin() + kFftSize, fftBuf.end(), 0.0f);
    window.multiplyWithWindowingTable (fftBuf.data(), (size_t) kFftSize);
    fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
    const double fs = ed.proc.currentRate.load();
    const double binHz = fs / kFftSize;
    const float norm = 2.0f / ((float) kFftSize * 0.35875f);
    for (int i = 0; i < kPts; ++i)
    {
        const double f = freqs[(size_t) i];
        const double f0 = f * std::pow (3000.0, -0.5 / (kPts - 1)), f1 = f * std::pow (3000.0, 0.5 / (kPts - 1));
        const double b0 = f0 / binHz, b1 = f1 / binHz;
        float m = 0.0f;
        if (b1 - b0 < 1.0)
        {
            const double bf = f / binHz;
            const int k = jlimit (0, kFftSize / 2 - 2, (int) bf);
            const float t = (float) (bf - k);
            m = fftBuf[(size_t) k] * (1.0f - t) + fftBuf[(size_t) k + 1] * t;
        }
        else
            for (int k = jmax (0, (int) b0); k <= jmin (kFftSize / 2 - 1, (int) b1); ++k) m = jmax (m, fftBuf[(size_t) k]);
        float db = Decibels::gainToDecibels (m * norm, -150.0f) + 4.5f * (float) std::log2 (f / 1000.0);   // pente 4,5 dB/oct
        if (f > fs * 0.5) db = -150.0f;
        auto& o = spec[(size_t) i];
        o += (db - o) * (db > o ? (fast ? 0.75f : 0.6f) : 0.16f);
    }
}

void Display::updateSpectrum()
{
    const int mode = ed.proc.analyzerMode.load();
    auto pull = [&] (QmixProcessor::Fifo& fifo, std::vector<float>& ring, int& pos)
    {
        for (;;)
        {
            const int got = fifo.pull (scratch.data(), (int) scratch.size());
            if (got <= 0) break;
            for (int i = 0; i < got; ++i) { ring[(size_t) pos] = scratch[(size_t) i]; pos = (pos + 1) % kFftSize; }
        }
    };
    pull (ed.proc.postFifo, ringPost, ringPosPost);
    pull (ed.proc.preFifo, ringPre, ringPosPre);
    if (mode >= 1) analyse (ringPost, ringPosPost, specPost, false);
    if (mode == 2) analyse (ringPre, ringPosPre, specPre, false);
    if (mode > 0) ed.askRepaint (getBounds());
}

Point<float> Display::nodePos (int b) const
{
    const auto v = ed.proc.bandValues (b);
    const double scale = ed.proc.scaleParam->load() * 0.01;
    double db = 0.0;
    if (qmix::hasGain (v.type)) db = v.gain * scale;
    else if (qmix::hasSlope (v.type))
    {
        const double fs = ed.proc.currentRate.load();
        db = jlimit (-ed.rangeDb(), ed.rangeDb(), qmix::responseDb (qmix::design (v.type, v.freq, 0, v.q, v.slope, fs), v.freq, fs));
    }
    return { xOf (v.freq), yOf (jlimit (-ed.rangeDb() * 1.08, ed.rangeDb() * 1.08, db)) };
}

int Display::nodeAt (Point<float> p) const
{
    const float s = ed.sc();
    int best = -1; float bd = 11.0f * s;
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        if (ed.proc.bandParam[b].used->load() < 0.5f) continue;
        const float d = nodePos (b).getDistanceFrom (p);
        if (d < bd || (b == ed.selected && d < bd + 2.0f * s)) { bd = d; best = b; }
    }
    return best;
}

void Display::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto full = getLocalBounds().toFloat();
    const auto p = plot();
    const bool power = ed.proc.powerParam->load() > 0.5f;

    // fond de l'écran
    g.fillAll (cBg);
    ColourGradient bg (theme().displayTop, 0, full.getY(), theme().displayBottom, 0, full.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (full, 10.0f * s);

    // grille : fréquences
    g.setFont (ed.font (1, 9.5f * s));
    for (double dec = 10.0; dec < 30000.0; dec *= 10.0)
        for (int m = 1; m < 10; ++m)
        {
            const double f = dec * m;
            if (f < 10.0 || f > 30000.0) continue;
            const float x = xOf (f);
            g.setColour (m == 1 ? cGridMajor : cGrid);
            g.drawVerticalLine ((int) x, p.getY(), p.getBottom());
            const bool lab = (m == 2 || m == 5 || m == 1) && f >= 20.0 && f <= 20000.0;
            if (lab)
            {
                g.setColour (cLabel);
                const String t = f >= 1000.0 ? String ((int) (f / 1000.0)) + "k" : String ((int) f);
                g.drawText (t, Rectangle<float> (x - 20 * s, p.getBottom() + 2 * s, 40 * s, 14 * s), Justification::centred, false);
            }
        }
    // grille : gain
    const double R = ed.rangeDb();
    const double step = R <= 6 ? 2 : R <= 12 ? 3 : 6;
    for (double d = -R; d <= R + 0.01; d += step)
    {
        const float y = yOf (d);
        g.setColour (std::abs (d) < 0.01 ? cGridMajor.brighter (0.25f) : cGrid);
        g.drawHorizontalLine ((int) y, p.getX(), p.getRight());
        g.setColour (std::abs (d) < 0.01 ? cDim : cLabel);
        g.drawText ((d > 0 ? "+" : "") + String ((int) d), Rectangle<float> (p.getRight() + 2 * s, y - 7 * s, 26 * s, 14 * s), Justification::centredLeft, false);
    }

    g.saveState();
    g.reduceClipRegion (p.toNearestInt());

    // analyseur
    const int mode = ed.proc.analyzerMode.load();
    auto specY = [&] (float db) { return p.getY() + p.getHeight() * jlimit (0.0f, 1.2f, (-db - 6.0f) / 90.0f); };
    auto specPath = [&] (const std::vector<float>& sp, bool close)
    {
        Path path;
        const double nyq = ed.proc.currentRate.load() * 0.5;
        float lastX = p.getX();
        for (int i = 0; i < kPts; ++i)
        {
            if (freqs[(size_t) i] > nyq) break;                     // rien au-delà de Nyquist
            const float x = p.getX() + p.getWidth() * (float) i / (kPts - 1);
            const float y = specY (sp[(size_t) i]);
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            lastX = x;
        }
        if (close) { path.lineTo (lastX, p.getBottom() + 4); path.lineTo (p.getX(), p.getBottom() + 4); path.closeSubPath(); }
        return path;
    };
    if (mode == 2)
    {
        g.setColour (theme().preLine.withAlpha (0.35f));
        g.strokePath (specPath (specPre, false), PathStrokeType (1.0f * s));
    }
    if (mode >= 1)
    {
        auto fill = specPath (specPost, true);
        ColourGradient sg (theme().specTop.withAlpha (0.42f), 0, p.getY() + p.getHeight() * 0.2f, theme().specBottom.withAlpha (0.10f), 0, p.getBottom(), false);
        g.setGradientFill (sg);
        g.fillPath (fill);
        g.setColour (theme().specLine.withAlpha (0.45f));
        g.strokePath (specPath (specPost, false), PathStrokeType (1.0f * s));
    }

    // courbes des bandes
    auto curvePath = [&] (const std::vector<float>& db, bool close)
    {
        Path path;
        for (int i = 0; i < kPts; ++i)
        {
            const float x = p.getX() + p.getWidth() * (float) i / (kPts - 1);
            const float y = yOf (jlimit (-R * 1.6, R * 1.6, (double) db[(size_t) i]));
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        if (close) { path.lineTo (p.getRight(), yOf (0)); path.lineTo (p.getX(), yOf (0)); path.closeSubPath(); }
        return path;
    };
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const auto v = ed.proc.bandValues (b);
        if (! v.used) continue;
        const bool focus = b == ed.selected || b == hover;
        const auto c = bandColour (b).withMultipliedSaturation (v.on && power ? 1.0f : 0.0f);
        g.setColour (c.withAlpha (focus ? 0.20f : ((v.type == qmix::lowCut || v.type == qmix::highCut) ? 0.035f : 0.07f)));
        g.fillPath (curvePath (bandDb[(size_t) b], true));
        if (focus)
        {
            g.setColour (c.withAlpha (0.75f));
            g.strokePath (curvePath (bandDb[(size_t) b], false), PathStrokeType (1.3f * s));
        }
        if (isDyn[(size_t) b])                                    // bande dynamique : limite de la plage en pointillés
        {
            Path dashed;
            const float dl[2] = { 4.0f * s, 3.0f * s };
            PathStrokeType (1.1f * s).createDashedStroke (dashed, curvePath (rangeDb[(size_t) b], false), dl, 2);
            g.setColour (c.withAlpha (focus ? 0.8f : 0.45f));
            g.fillPath (dashed);
        }
    }

    // side chain libre de la bande sélectionnée : étendue écoutée
    if (ed.selected >= 0)
    {
        const auto& bp = ed.proc.bandParam[ed.selected];
        const auto v = ed.proc.bandValues (ed.selected);
        if (v.used && isDyn[(size_t) ed.selected] && ! v.spectral && bp.dynauto->load() > 0.5f && bp.scFilt->load() > 0.5f)
        {
            const float a = xOf (jmin (bp.scLow->load(), bp.scHigh->load())), b = xOf (jmax (bp.scLow->load(), bp.scHigh->load())), y = p.getBottom() - 7.0f * s;
            const auto c = bandColour (ed.selected);
            g.setColour (c.withAlpha (0.05f)); g.fillRect (Rectangle<float> (a, p.getY(), b - a, p.getHeight()));
            g.setColour (c.withAlpha (0.7f)); g.drawLine (a, y, b, y, 1.6f * s);
            for (float x : { a, b }) g.drawLine (x, y - 4.0f * s, x, y + 4.0f * s, 1.6f * s);
        }
    }

    // courbe totale (halo selon Glow)
    {
        const auto path = curvePath (sumDb, false);
        const auto c = power ? theme().curve : Colour (0xff6c7480);
        const float gl = ed.glow();
        if (power)
        {
            g.setColour (cAccent.withAlpha (0.05f * gl)); g.strokePath (path, PathStrokeType (10.0f * s, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (cAccent.withAlpha (0.09f * gl)); g.strokePath (path, PathStrokeType (5.5f * s, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (path, PathStrokeType (2.0f * s, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.restoreState();

    // points des bandes
    bool any = false;
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const auto v = ed.proc.bandValues (b);
        if (! v.used) continue;
        any = true;
        const auto np = nodePos (b);
        const bool sel = b == ed.selected, hov = b == hover;
        const auto c = bandColour (b);
        const float rr = (sel || hov ? 7.5f : 6.5f) * s;
        if (v.on && power)
        {
            ColourGradient halo (c.withAlpha ((sel ? 0.45f : 0.22f) * ed.glow()), np.x, np.y, c.withAlpha (0.0f), np.x + rr * 3.2f, np.y, true);
            g.setGradientFill (halo);
            g.fillEllipse (Rectangle<float> (rr * 6.4f, rr * 6.4f).withCentre (np));
        }
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillEllipse (Rectangle<float> (rr * 2.0f + 2.0f * s, rr * 2.0f + 2.0f * s).withCentre (np.translated (0.8f * s, 1.0f * s)));
        if (v.on)
        {
            ColourGradient fillc (c.brighter (0.35f), np.x - rr * 0.6f, np.y - rr * 0.6f, c.darker (0.25f), np.x + rr * 0.7f, np.y + rr * 0.7f, false);
            g.setGradientFill (fillc);
            g.fillEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (np));
        }
        else
        {
            g.setColour (theme().displayTop);
            g.fillEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (np));
            g.setColour (c.withAlpha (0.7f));
            g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (np).reduced (0.7f * s), 1.4f * s);
        }
        if (isDyn[(size_t) b] && v.on)
        {
            const double scale = ed.proc.scaleParam->load() * 0.01;
            const float y0 = np.y, y1 = yOf (jlimit (-ed.rangeDb() * 1.08, ed.rangeDb() * 1.08, (double) (v.gain + v.range) * scale));
            g.setColour (c.withAlpha (0.55f));
            g.drawLine (np.x, y0 + (y1 > y0 ? rr : -rr), np.x, y1, 1.6f * s);
            g.fillEllipse (Rectangle<float> (4.0f * s, 4.0f * s).withCentre ({ np.x, y1 }));
            const float amt = std::abs (v.range) > 0.01f ? jlimit (0.0f, 1.0f, std::abs (ed.proc.dynDb[b].load()) / (std::abs (v.range) * (float) scale + 1.0e-6f)) : 0.0f;
            Path arc; arc.addCentredArc (np.x, np.y, rr + 4.0f * s, rr + 4.0f * s, 0.0f, 0.0f, MathConstants<float>::twoPi * jmax (0.02f, amt), true);
            g.setColour (c.withAlpha (0.25f)); g.drawEllipse (Rectangle<float> (rr * 2 + 8 * s, rr * 2 + 8 * s).withCentre (np), 1.4f * s);
            g.setColour (c); g.strokePath (arc, PathStrokeType (2.0f * s, PathStrokeType::curved, PathStrokeType::rounded));
        }
        if (sel)
        {
            g.setColour (Colours::white.withAlpha (0.9f));
            g.drawEllipse (Rectangle<float> (rr * 2 + 5 * s, rr * 2 + 5 * s).withCentre (np), 1.4f * s);
        }
        g.setColour (v.on ? theme().nodeText : c);
        g.setFont (ed.font (2, 8.8f * s));
        g.drawText (String (b + 1), Rectangle<float> (rr * 2, rr * 2).withCentre (np.translated (0, 0.4f * s)), Justification::centred, false);

        if (hov && dragBand < 0)                                  // bulle de lecture
        {
            String t = hzStr (v.freq) + (qmix::hasGain (v.type) ? "   " + dbStr (v.gain) : String()) + "   " + qStr (v.q);
            if (isDyn[(size_t) b]) t << "   DYN " << dbStr (ed.proc.dynDb[b].load());
            g.setFont (ed.font (1, 10.5f * s));
            const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 16 * s;
            auto br = Rectangle<float> (tw, 20 * s).withCentre (np.translated (0, -24 * s));
            br = br.withX (jlimit (p.getX(), p.getRight() - tw, br.getX()));
            if (br.getY() < p.getY()) br = br.withY (np.y + 14 * s);
            g.setColour (theme().panelTop.withAlpha (0.93f)); g.fillRoundedRectangle (br, 6 * s);
            g.setColour (c.withAlpha (0.6f)); g.drawRoundedRectangle (br, 6 * s, 1.0f);
            g.setColour (cText); g.drawText (t, br, Justification::centred, false);
        }
    }
    if (! any)
    {
        const auto hr = p.withSizeKeepingCentre (230 * s, 26 * s).translated (0, 52 * s);
        g.setColour (theme().displayTop.withAlpha (0.88f)); g.fillRoundedRectangle (hr, 13 * s);
        g.setColour (theme().panelBorder); g.drawRoundedRectangle (hr, 13 * s, 1.0f);
        g.setColour (cText.withAlpha (0.85f));
        g.setFont (ed.font (1, 12.0f * s));
        g.drawText ("Double-click to add a band", hr, Justification::centred, false);
    }

    // cadre en creux (ombre intérieure côté lumière)
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (full.reduced (0.5f), 10.0f * s, 1.2f);
    g.setColour (Colours::white.withAlpha (0.045f));
    g.drawLine (full.getX() + 10 * s, full.getBottom() - 0.5f, full.getRight() - 10 * s, full.getBottom() - 0.5f, 1.0f);
}

void Display::mouseMove (const MouseEvent& e)
{
    const int h = nodeAt (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void Display::mouseExit (const MouseEvent&) { if (hover >= 0) { hover = -1; repaint(); } }

void Display::mouseDown (const MouseEvent& e)
{
    const int n = nodeAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (n >= 0) { ed.selectBand (n); ed.showBandMenu (n); }
        else ed.showMainMenu();
        return;
    }
    if (n < 0) { ed.selectBand (-1); return; }
    ed.selectBand (n);
    dragBand = n;
    dragOrigin = e.position;
    const auto v = ed.proc.bandValues (n);
    dragF0 = v.freq; dragG0 = v.gain;
    for (auto* id : { "freq", "gain" })
        if (auto* p = ed.proc.apvts.getParameter (QmixProcessor::bandId (n, id))) p->beginChangeGesture();
}

void Display::mouseDrag (const MouseEvent& e)
{
    if (dragBand < 0) return;
    const float k = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto d = (e.position - dragOrigin) * k;
    const double f = jlimit (10.0, 30000.0, hzAt (xOf (dragF0) + d.x));
    const auto v = ed.proc.bandValues (dragBand);
    auto* pf = ed.proc.apvts.getParameter (QmixProcessor::bandId (dragBand, "freq"));
    pf->setValueNotifyingHost (pf->convertTo0to1 ((float) f));
    if (qmix::hasGain (v.type))
    {
        const double scale = jmax (0.01, ed.proc.scaleParam->load() * 0.01);
        const double gdb = jlimit (-30.0, 30.0, (dbAt (yOf (dragG0 * scale) + d.y)) / scale);
        auto* pg = ed.proc.apvts.getParameter (QmixProcessor::bandId (dragBand, "gain"));
        pg->setValueNotifyingHost (pg->convertTo0to1 ((float) gdb));
    }
    ed.proc.presetDirty = true;
}

void Display::mouseUp (const MouseEvent&)
{
    if (dragBand < 0) return;
    for (auto* id : { "freq", "gain" })
        if (auto* p = ed.proc.apvts.getParameter (QmixProcessor::bandId (dragBand, id))) p->endChangeGesture();
    dragBand = -1;
    repaint();
}

void Display::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const int n = nodeAt (e.position);
    if (n >= 0)
    {
        const auto v = ed.proc.bandValues (n);
        ed.proc.setBandParam (n, "on", v.on ? 0.0f : 1.0f);
        return;
    }
    if (! plot().contains (e.position)) return;
    const double f = jlimit (10.0, 30000.0, hzAt (e.position.x));
    const int type = f < 30.0 ? qmix::lowCut : f > 16000.0 ? qmix::highCut : qmix::bell;
    const double scale = jmax (0.01, ed.proc.scaleParam->load() * 0.01);
    const int b = ed.proc.createBand ((float) f, (float) jlimit (-30.0, 30.0, dbAt (e.position.y) / scale), type);
    if (b >= 0) ed.selectBand (b);
    else ed.showStatus ("All 24 bands are in use");
}

void Display::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int b = nodeAt (e.position) >= 0 ? nodeAt (e.position) : ed.selected;
    if (b < 0) return;
    auto* pq = ed.proc.apvts.getParameter (QmixProcessor::bandId (b, "q"));
    const float step = (e.mods.isShiftDown() ? 0.01f : 0.04f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * jmin (1.0f, std::abs (w.deltaY) * 4.0f);
    pq->beginChangeGesture();
    pq->setValueNotifyingHost (jlimit (0.0f, 1.0f, pq->getValue() + step));
    pq->endChangeGesture();
    ed.proc.presetDirty = true;
}

//==============================================================================
//  Fenêtre
//==============================================================================
QmixEditor::QmixEditor (QmixProcessor& p)
    : AudioProcessorEditor (p), proc (p), display (*this), panel (*this), outKnob (*this, "OUTPUT"), scaleKnob (*this, "GAIN SCALE"), colorKnob (*this, "COLOR")
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    menuLnf.f = fonts;
    logo = Drawable::createFromImageData (BinaryData::NineHandsLogoWhite_svg, BinaryData::NineHandsLogoWhite_svgSize);
    outKnob.onFacade = scaleKnob.onFacade = true;

    setOpaque (true);
    addAndMakeVisible (display);
    addChildComponent (panel);
    addAndMakeVisible (outKnob);
    addAndMakeVisible (scaleKnob);
    addAndMakeVisible (colorKnob);
    addAndMakeVisible (pills);
    colorKnob.attach (proc.apvts.getParameter ("color"), cAccent, false);
    colorKnob.format = [] (float v) { return String ((int) std::round (v)) + " %"; };
    colorKnob.onFacade = true;
    outKnob.attach (proc.apvts.getParameter ("output"), cAccent, true);
    outKnob.format = [] (float v) { return dbStr (v); };
    scaleKnob.attach (proc.apvts.getParameter ("scale"), cAccent, false);
    scaleKnob.format = [] (float v) { return String ((int) std::round (v)) + " %"; };

    setResizable (true, true);
    setResizeLimits (kW, kH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    // taille de la fenêtre : celle choisie pour elle (le temps de la session), sinon la taille par défaut
    sizeKeeper.open (*this, nhsize::file ("QMix"), proc.ownSize, { { 60, scaleWidth (0) }, { 75, scaleWidth (1) }, { 100, scaleWidth (2) } },
                     kMaxW, [this] (int w) { setSize (w, roundToInt ((double) w * kH / kW)); }, NineHandsSize::SizeKeeper::byWidth);

    for (int b = 0; b < qmix::kNumBands; ++b) lastVals[(size_t) b] = proc.bandValues (b);
    lastOut = proc.outParam->load(); lastScale = proc.scaleParam->load(); lastColor = proc.colorParam->load(); lastPower = proc.powerParam->load() > 0.5f;
    lastPresetSerial = proc.presetSerial.load();
    powerGlow = lastPower ? 1.0f : 0.0f;
    lastMidiAct = proc.midiActivity.load();
    display.rebuildCurves();
    startTimerHz (30);
}

QmixEditor::~QmixEditor() { PopupMenu::dismissAllActiveMenus(); stopTimer(); hostLock.detach(); }

Font QmixEditor::font (int w, float h) const { return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h); }

int QmixEditor::scaleWidth (int idx)
{
    static const int ws[3] = { kW, 1200, 1600 };
    return ws[jlimit (0, 2, idx)];
}

void QmixEditor::resized()
{
    const float s = sc();
    display.setBounds (Rectangle<float> (10 * s, 46 * s, 940 * s, 424 * s).toNearestInt());
    panel.setBounds (Rectangle<float> (0, 0, panel.desiredWidth() * s, panel.desiredHeight() * s).withCentre ({ 480 * s, (470 - 14 - panel.desiredHeight() * 0.5f) * s }).toNearestInt());
    panel.resized();
    for (auto* k : { &colorKnob, &scaleKnob, &outKnob }) k->ringScale = 0.76f;
    colorKnob.setBounds (Rectangle<float> (690 * s, 474 * s, 64 * s, 64 * s).toNearestInt());
    scaleKnob.setBounds (Rectangle<float> (772 * s, 474 * s, 64 * s, 64 * s).toNearestInt());
    outKnob.setBounds   (Rectangle<float> (860 * s, 474 * s, 64 * s, 64 * s).toNearestInt());
    pills.setBounds (getLocalBounds());
    pills.toFront (false);
    if (! (hostLock.hostMaximized()))
        hostLock.setMinimumSize (kW, kH);
}

// ------------------------------------------------------------------ zones de la façade
Rectangle<float> QmixEditor::pill() const     { const float s = sc(); return Rectangle<float> (236 * s, 24 * s).withCentre ({ 480 * s, 23 * s }); }
Rectangle<float> QmixEditor::pillPrev() const { const auto p = pill(); return p.withWidth (p.getHeight() * 0.9f); }
Rectangle<float> QmixEditor::pillNext() const { const auto p = pill(); return p.withTrimmedLeft (p.getWidth() - p.getHeight() * 0.9f); }
Rectangle<float> QmixEditor::powerRect() const { const float s = sc(); return Rectangle<float> (24 * s, 24 * s).withCentre ({ 930 * s, 23 * s }); }
Rectangle<float> QmixEditor::segAnalyzer (int i) const { const float s = sc(); return { (24 + 54 * i) * s, 498 * s, 52 * s, 22 * s }; }
Rectangle<float> QmixEditor::segMode (int i) const     { const float s = sc(); return { (624 + 68 * i) * s, 12 * s, 66 * s, 22 * s }; }
Rectangle<float> QmixEditor::segChar (int i) const    { const float s = sc(); return { (508 + 54 * i) * s, 498 * s, 52 * s, 22 * s }; }
Rectangle<float> QmixEditor::segRange (int i) const    { const float s = sc(); return { (226 + 40 * i) * s, 498 * s, 38 * s, 22 * s }; }

void QmixEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    const float s = sc();
    g.fillAll (cBg);
    paintFacade (g, getLocalBounds().toFloat(), false);

    // logo NINE HANDS | DSP + nom
    if (auto* lg = logo.get())
        lg->drawWithin (g, Rectangle<float> (18 * s, 17 * s, 132 * s, 12 * s), RectanglePlacement::xLeft | RectanglePlacement::yMid, 0.92f);
    g.setColour (theme().facadeText.withAlpha (0.18f));
    g.fillRect (Rectangle<float> (162 * s, 14 * s, 1.0f, 18 * s));
    g.setColour (theme().facadeText);
    g.setFont (font (2, 18 * s));
    g.drawText ("QMix", Rectangle<float> (174 * s, 12 * s, 70 * s, 22 * s), Justification::centredLeft, false);
    g.setColour (theme().facadeDim);
    g.setFont (font (1, 8.6f * s).withExtraKerningFactor (0.16f));
    g.drawText ("PARAMETRIC EQ", Rectangle<float> (228 * s, 15 * s, 120 * s, 18 * s), Justification::centredLeft, false);

    // pastille presets / ligne d'état
    {
        const auto p = pill();
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (p.translated (0, 1.0f), p.getHeight() * 0.5f);         // arête éclairée (bas)
        g.setColour (theme().pillBorder.darker (0.3f));
        g.fillRoundedRectangle (p.expanded (1.0f), p.getHeight() * 0.5f + 1.0f);
        g.setColour (cFace);
        g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        g.setColour (theme().pillBorder);
        g.drawRoundedRectangle (p.reduced (0.5f), p.getHeight() * 0.5f, 1.0f);
        g.setFont (font (1, 12.6f * s));
        for (int side = 0; side < 2; ++side)
        {
            const auto r = side == 0 ? pillPrev() : pillNext();
            const bool hl = hoverZone == (side == 0 ? 1 : 2);
            Path t;
            const float cx = r.getCentreX() + (side == 0 ? 2.0f : -2.0f) * s, cy = r.getCentreY(), h = 5.5f * 0.548f * s * 1.75f;
            if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
            else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
            g.setColour (hl ? Colours::white : cText.withAlpha (0.6f));
            g.fillPath (t);
        }
        if (statusAlpha > 0.0f)                                // la ligne d'état remplace le nom entre les flèches, toujours affichées
        {
            g.setColour (cAccent);
            nhstatus::draw (g, status, p.reduced (p.getHeight() * 0.95f, 0), Justification::centred);   // chiffres à chasse fixe
        }
        else
        {
            g.setColour (cText);
            const String name = proc.presetName + (proc.presetDirty.load() ? " *" : "");
            g.drawFittedText (name, p.reduced (p.getHeight() * 0.95f, 0).toNearestInt(), Justification::centred, 1, 0.8f);
        }
    }


    // interrupteur général
    {
        const auto r = powerRect();
        const auto c = cAccent;
        if (powerGlow > 0.01f)
        {
            ColourGradient halo (c.withAlpha (0.35f * glow() * powerGlow), r.getCentreX(), r.getCentreY(), c.withAlpha (0.0f), r.getCentreX() + r.getWidth(), r.getCentreY(), true);
            g.setGradientFill (halo);
            g.fillEllipse (r.expanded (r.getWidth() * 0.5f));
        }
        g.setColour (cFace);
        g.fillEllipse (r);
        g.setColour (theme().pillBorder);
        g.drawEllipse (r.reduced (0.5f), 1.0f);
        QmixMenu::drawIco (g, QmixMenu::icoBypass, r.reduced (5.5f * s), c.interpolatedWith (cDim.withAlpha (0.6f), 1.0f - powerGlow));
    }

    // barre du bas : analyseur + échelle ; en haut : mode de traitement
    auto seg = [&] (Rectangle<float> r, const String& t, bool on, bool first, bool last)
    {
        Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 6 * s, 6 * s, first, last, first, last);
        g.setColour (theme().segBg);
        g.fillPath (p);
        if (on) { g.setColour (cAccent.withAlpha (0.18f)); g.fillPath (p); }
        g.setColour (on ? cAccent.withAlpha (0.8f) : theme().segBorder);
        g.strokePath (p, PathStrokeType (1.0f));
        g.setColour (on ? Colours::white : theme().facadeDim);
        g.setFont (font (1, 10.5f * s));
        g.drawText (t, r, Justification::centred, false);
    };
    g.setFont (font (2, 8.6f * s).withExtraKerningFactor (0.16f));
    g.setColour (theme().facadeDim);
    g.drawText ("ANALYZER", Rectangle<float> (24 * s, 482 * s, 160 * s, 14 * s), Justification::centredLeft, false);
    g.drawText ("RANGE", Rectangle<float> (226 * s, 482 * s, 160 * s, 14 * s), Justification::centredLeft, false);
    static const char* an[3] = { "OFF", "POST", "PRE+POST" };
    for (int i = 0; i < 3; ++i) seg (segAnalyzer (i).withWidth (i == 2 ? 70 * s : 52 * s).withX (segAnalyzer (i).getX() + (i == 2 ? 0 : 0)), an[i], proc.analyzerMode.load() == i, i == 0, i == 2);
    const String md[4] = { "ZERO LAT", qmix::flavourShort (proc.analogFlavour.load()), "NATURAL", "LINEAR" };
    for (int i = 0; i < 4; ++i) seg (segMode (i), md[i], proc.phaseMode.load() == kModeOrder[i], i == 0, i == 3);
    g.setFont (font (2, 8.6f * s).withExtraKerningFactor (0.16f));
    g.setColour (theme().facadeDim);
    g.drawText ("CHARACTER", Rectangle<float> (508 * s, 482 * s, 160 * s, 14 * s), Justification::centredLeft, false);
    static const char* ch[3] = { "CLEAN", "SUBTLE", "WARM" };
    for (int i = 0; i < 3; ++i) seg (segChar (i), ch[i], (int) proc.characterParam->load() == i, i == 0, i == 2);
    static const char* rn[4] = { "6", "12", "24", "30" };
    for (int i = 0; i < 4; ++i) seg (segRange (i), String (rn[i]) + " dB", proc.rangeIdx.load() == i, i == 0, i == 3);

    // nombre de bandes utilisées
    int used = 0;
    for (int b = 0; b < qmix::kNumBands; ++b) used += proc.bandParam[b].used->load() > 0.5f ? 1 : 0;
    g.setFont (font (1, 10.5f * s));
    g.setColour (theme().facadeDim);
    g.drawText (String (used) + " / 24 BANDS", Rectangle<float> (404 * s, 480 * s, 100 * s, 18 * s), Justification::centredLeft, false);
    const int lat = proc.currentLatency();
    const double ms = 1000.0 * lat / jmax (1.0, proc.currentRate.load());
    g.drawText ("LATENCY  " + (lat == 0 ? String ("0 ms") : String (ms, 1) + " ms"), Rectangle<float> (404 * s, 500 * s, 100 * s, 18 * s), Justification::centredLeft, false);
}

void QmixEditor::mouseMove (const MouseEvent& e)
{
    const int z = pillPrev().contains (e.position) ? 1 : pillNext().contains (e.position) ? 2 : 0;
    if (z != hoverZone) { hoverZone = z; repaint (pill().expanded (4).toNearestInt()); }
}

void QmixEditor::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (e.mods.isPopupMenu())
    {
        if (segMode (3).contains (p)) showQualityMenu();
        else if (segMode (1).contains (p)) showFlavourMenu();
        else showMainMenu();
        return;
    }
    if (pill().contains (p))
    {
        statusTime = -10.0;                                    // la ligne d'état ne bloque pas les clics
        if (pillPrev().contains (p)) prevNextPreset (-1);
        else if (pillNext().contains (p)) prevNextPreset (1);
        else
        {
            PopupMenu m; m.setLookAndFeel (&menuLnf);
            QmixMenu::addHeader (m, fonts, QmixMenu::icoPreset, cAccent, "Presets", proc.presetName);
            const auto& fp = QmixProcessor::factoryPresets();
            for (int i = 0; i < (int) fp.size(); ++i)
                m.addItem (i + 1, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
            m.addSeparator();
            m.addItem (900, "Save Preset...");
            m.addItem (901, "Load Preset...");
            m.showMenuAsync (NineHandsWindow::centredOn (m, menuLnf, localAreaToGlobal (pill().toNearestInt())), [this, alive = Component::SafePointer<Component> (this)] (int r)
            {
                if (alive == nullptr) return;
                if (r >= 1 && r < 900) { proc.loadFactoryPreset (r - 1); selectBand (-1); }
                else if (r == 900) savePreset();
                else if (r == 901) loadPreset();
                repaint();
            });
        }
        return;
    }
    if (powerRect().contains (p))
    {
        auto* pw = proc.apvts.getParameter ("power");
        pw->setValueNotifyingHost (pw->getValue() > 0.5f ? 0.0f : 1.0f);
        return;
    }
    for (int i = 0; i < 3; ++i) if (segAnalyzer (i).withWidth (i == 2 ? 70 * sc() : 52 * sc()).contains (p)) { proc.analyzerMode = i; repaint(); display.repaint(); return; }
    for (int i = 0; i < 4; ++i) if (segRange (i).contains (p)) { proc.rangeIdx = i; display.rebuildCurves(); repaint(); return; }
    for (int k = 0; k < 4; ++k) if (segMode (k).contains (p))
    {
        const int i = kModeOrder[k];
        if (i == qmix::linearPhase && proc.phaseMode.load() == qmix::linearPhase) { showQualityMenu(); return; }
        if (i == qmix::analog && proc.phaseMode.load() == qmix::analog) { showFlavourMenu(); return; }
        proc.phaseMode = i; display.rebuildCurves(); repaint(); showStatus (String (qmix::modeName (i)).toUpperCase());
        return;
    }
    for (int i = 0; i < 3; ++i) if (segChar (i).contains (p))
    {
        auto* c = proc.apvts.getParameter ("character");
        c->setValueNotifyingHost (c->convertTo0to1 ((float) i));
        return;
    }
    selectBand (-1);
}

void QmixEditor::prevNextPreset (int dir)
{
    const int n = (int) QmixProcessor::factoryPresets().size();
    const int cur = proc.currentPreset.load();
    proc.loadFactoryPreset (((cur < 0 ? 0 : cur) + dir + n) % n);
    selectBand (-1);
    repaint();
}

static File presetFolder()
{
    auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Nine Hands DSP").getChildFile ("QMix");
    f.createDirectory();
    return f;
}

void QmixEditor::savePreset()
{
    chooser = std::make_unique<FileChooser> ("Save QMix preset", presetFolder().getChildFile (proc.presetName + ".qmix"), "*.qmix");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = NineHandsSettings::withExtension (f, "qmix");
        if (auto xml = proc.savePresetTree().createXml()) xml->writeTo (f);
        proc.presetName = f.getFileNameWithoutExtension();
        proc.presetDirty = false; proc.currentPreset = -1;
        repaint();
    });
}

void QmixEditor::loadPreset()
{
    chooser = std::make_unique<FileChooser> ("Load QMix preset", presetFolder(), "*.qmix");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        if (auto xml = XmlDocument::parse (f))
            proc.loadPresetTree (ValueTree::fromXml (*xml), f.getFileNameWithoutExtension());
        selectBand (-1);
        repaint();
    });
}

void QmixEditor::selectBand (int b)
{
    if (b >= 0 && proc.bandParam[b].used->load() < 0.5f) b = -1;
    selected = b;
    panel.setBand (b);
    resized();
    display.repaint();
}

void QmixEditor::showStatus (const String& s) { status = s; statusTime = nowS(); }

String QmixEditor::bandSummary (int b) const
{
    const auto v = proc.bandValues (b);
    String t = "BAND " + String (b + 1) + "  " + qmix::typeShort (v.type) + "  " + hzStr (v.freq);
    if (qmix::hasGain (v.type)) t << "  " << dbStr (v.gain);
    if (qmix::hasSlope (v.type) && (v.type != qmix::bell || v.slope > 12.05f)) t << "  " << slopeText (b);
    t << "  " << qStr (v.q);
    if (v.place != 0) t << "  " << qmix::placementShort (v.place);
    if (qmix::dynActive (v.dyn, v.type, v.range)) t << "  DYN " << (v.threshAuto ? String ("AUTO") : String (v.thresh, 1)) << " / " << dbStr (v.range) << (v.spectral && proc.dynamicsAvailable() ? "  SPECTRAL" : "") << (proc.dynamicsAvailable() ? "" : "  (OFF: LINEAR ") << (proc.dynamicsAvailable() ? String() : String (qmix::linearQualityName (proc.lpQuality.load())).toUpperCase() + ")");
    if (! v.on) t << "  OFF";
    return t;
}

// texte de la pente (format du réglage) et version courte pour la puce
String QmixEditor::slopeText (int band) const
{
    if (auto* p = proc.apvts.getParameter (QmixProcessor::bandId (band, "slope"))) return p->getCurrentValueAsText();
    return {};
}
String QmixEditor::slopeShort (int band) const
{
    const auto t = slopeText (band);
    return t == "Brickwall" ? String ("BRICK") : t.upToFirstOccurrenceOf ("/", false, false);
}
String QmixEditor::slopeMenuText (int i)
{
    const double db = qmix::slopeMenuDb (i);
    return qmix::isBrickwall (db) ? String ("Brickwall") : String ((int) db) + " dB/oct";
}

// DYN : coupe la dynamique, ou l'active avec une plage de -6 dB si la plage est à 0 (bande statique)
void QmixEditor::toggleDynamic (int band, bool currentlyOn)
{
    const auto v = proc.bandValues (band);
    if (currentlyOn) { proc.setBandParam (band, "dyn", 0.0f); return; }
    if (std::abs (v.range) < 0.005f) proc.setBandParam (band, "range", -6.0f);
    proc.setBandParam (band, "dyn", 1.0f);
}

// ------------------------------------------------------------------ menus (toujours ouverts là où on clique)
PopupMenu::Options QmixEditor::menuAt() const { return PopupMenu::Options().withMousePosition(); }

void QmixEditor::showTypeMenu (int band)
{
    const auto v = proc.bandValues (band);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoShape, bandColour (band), "Band " + String (band + 1), "Shape");
    for (int t = 0; t < qmix::numTypes; ++t) m.addItem (t + 1, qmix::typeName (t), true, v.type == t);
    m.showMenuAsync (menuAt(), [this, band, alive = Component::SafePointer<Component> (this)] (int r) { if (alive == nullptr) return; if (r > 0) proc.setBandParam (band, "type", (float) (r - 1)); });
}

void QmixEditor::showSlopeMenu (int band)
{
    const auto v = proc.bandValues (band);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoSlope, bandColour (band), "Band " + String (band + 1), "Slope");
    for (int i = 0; i < qmix::kNumSlopes; ++i) m.addItem (i + 1, slopeMenuText (i), true, std::abs (v.slope - qmix::slopeMenuDb (i)) < 0.05);
    m.showMenuAsync (menuAt(), [this, band, alive = Component::SafePointer<Component> (this)] (int r) { if (alive == nullptr) return; if (r > 0) proc.setBandParam (band, "slope", (float) qmix::slopePosFromDb (qmix::slopeMenuDb (r - 1))); });
}

void QmixEditor::showPlaceMenu (int band)
{
    const auto v = proc.bandValues (band);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoStereo, bandColour (band), "Band " + String (band + 1), "Stereo Placement");
    for (int i = 0; i < qmix::numPlacements; ++i) m.addItem (i + 1, qmix::placementName (i), true, v.place == i);
    if (proc.channelCount() > 2)
    {
        m.addSeparator();
        PopupMenu spk;
        addSpeakers (spk, band, 50);
        m.addSubMenu ("Speakers", spk);
    }
    m.showMenuAsync (menuAt(), [this, band, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 50) proc.setBandParam (band, "spk", (float) (r - 50));
        else if (r > 0) proc.setBandParam (band, "place", (float) (r - 1));
        panel.repaint();
    });
}

// enceintes sur lesquelles la bande agit (pistes surround) : seules celles de la piste sont proposées
void QmixEditor::addSpeakers (PopupMenu& m, int band, int firstId) const
{
    const unsigned here = proc.speakersPresent();
    for (int i = 0; i < qmix::kNumSpeakerChoices; ++i)
        if (i == 0 || (qmix::speakerMask (i) & here) != 0) m.addItem (firstId + i, qmix::speakerChoice (i).name, true, (int) proc.bandParam[band].speakers->load() == i);
}

void QmixEditor::showFlavourMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoEq, cAccent, "Analog", "Console Character");
    static const char* sub[qmix::numFlavours] = { "Clean (constant Q)", "Crisp", "Vintage" };
    for (int i = 0; i < qmix::numFlavours; ++i) m.addItem (1 + i, sub[i], true, proc.analogFlavour.load() == i);
    m.showMenuAsync (menuAt(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r <= 0) return;
        proc.analogFlavour = r - 1; proc.phaseMode = qmix::analog;
        showStatus ("ANALOG  " + String (qmix::flavourName (r - 1)).toUpperCase());
        display.rebuildCurves(); repaint();
    });
}

void QmixEditor::showQualityMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoEq, cAccent, "Linear Phase", "Quality / Latency");
    const double fs = jmax (1.0, proc.currentRate.load());
    for (int i = 0; i < qmix::numLinearQualities; ++i)
        m.addItem (1 + i, String (qmix::linearQualityName (i)) + "  (" + (i < 3 ? String (1000.0 * qmix::linearLatency (i, fs) / fs, 1) : String (roundToInt (1000.0 * qmix::linearLatency (i, fs) / fs))) + " ms" + (qmix::linearDynamics (i) ? ")" : ", No Dynamics)"), true, proc.lpQuality.load() == i);
    m.showMenuAsync (menuAt(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r > 0) { proc.lpQuality = r - 1; proc.phaseMode = qmix::linearPhase; display.rebuildCurves(); repaint(); }
    });
}

void QmixEditor::showBandMenu (int band)
{
    const auto v = proc.bandValues (band);
    const auto c = bandColour (band);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoEq, c, "Band " + String (band + 1), String (qmix::typeName (v.type)) + "  " + hzStr (v.freq));
    PopupMenu types, slopes, places, midi;
    for (int t = 0; t < qmix::numTypes; ++t) types.addItem (100 + t, qmix::typeName (t), true, v.type == t);
    for (int i = 0; i < qmix::kNumSlopes; ++i) slopes.addItem (200 + i, slopeMenuText (i), true, std::abs (v.slope - qmix::slopeMenuDb (i)) < 0.05);
    PopupMenu dynm;
    const bool dynAuto = proc.bandParam[band].dynauto->load() < 0.5f;             // Auto : seuil, attaque et retour suivent le signal
    dynm.addItem (600, "Auto", true, v.threshAuto);
    for (int i = 0; i < 3; ++i) dynm.addItem (610 + i, String ("Attack: ") + (i == 0 ? "Fast" : i == 1 ? "Medium" : "Slow"), ! dynAuto, ! dynAuto && std::abs (v.attack - 0.25f * (i + 1)) < 0.01f);
    for (int i = 0; i < 3; ++i) dynm.addItem (620 + i, String ("Release: ") + (i == 0 ? "Fast" : i == 1 ? "Medium" : "Slow"), ! dynAuto, ! dynAuto && std::abs (v.release - 0.25f * (i + 1)) < 0.01f);
    for (int i = 0; i < qmix::numPlacements; ++i) places.addItem (300 + i, qmix::placementName (i), true, v.place == i);
    const char* ids[5] = { "freq", "gain", "q", "thresh", "range" };
    const char* nm[5] = { "Frequency", "Gain", "Q", "Threshold", "Dynamic range" };
    for (int i = 0; i < (qmix::dynActive (v.dyn, v.type, v.range) ? 5 : 3); ++i)
    {
        const int pi = proc.paramIndexOf (QmixProcessor::bandId (band, ids[i]));
        const int cc = proc.ccForParam (pi);
        midi.addItem (400 + i, "MIDI Learn: " + String (nm[i]) + (cc >= 0 ? "  (CC " + String (cc) + ")" : String()), i != 1 || qmix::hasGain (v.type), proc.learnParam.load() == pi);
    }
    m.addSubMenu ("Shape", types);
    m.addSubMenu ("Slope", slopes, qmix::hasSlope (v.type));
    m.addSubMenu ("Stereo Placement", places, proc.channelCount() > 1);
    PopupMenu spk;
    addSpeakers (spk, band, 340);
    if (proc.channelCount() > 2) m.addSubMenu ("Speakers", spk);
    m.addItem (500, "Enabled", true, v.on);
    m.addItem (502, "Dynamic", qmix::canBeDynamic (v.type), qmix::dynActive (v.dyn, v.type, v.range));
    dynm.addSeparator();
    const auto& bp = proc.bandParam[band];
    dynm.addItem (630, "Spectral", true, bp.spec->load() > 0.5f);
    dynm.addItem (631, "Spectral Tilt", bp.spec->load() > 0.5f, bp.tilt->load() > 0.5f);
    PopupMenu scm;
    scm.addItem (640, "External", true, bp.scExt->load() > 0.5f);
    const bool manual = bp.dynauto->load() > 0.5f;                                          // seuil automatique : la bande écoute toujours sa propre zone
    scm.addItem (641, "Free Filtering", bp.spec->load() < 0.5f, manual && bp.scFilt->load() > 0.5f);
    scm.addItem (642, "Listen", true, manual && bp.scAud->load() > 0.5f);
    m.addSubMenu ("Dynamics", dynm, qmix::dynActive (v.dyn, v.type, v.range));
    m.addSubMenu ("Side Chain", scm, qmix::dynActive (v.dyn, v.type, v.range));
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSeparator();
    m.addItem (501, "Delete Band");
    m.showMenuAsync (menuAt(), [this, band, v, ids, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 100 && r < 200) proc.setBandParam (band, "type", (float) (r - 100));
        else if (r >= 200 && r < 300) proc.setBandParam (band, "slope", (float) qmix::slopePosFromDb (qmix::slopeMenuDb (r - 200)));
        else if (r == 600)
        {
            proc.setBandParam (band, "dynauto", v.threshAuto ? 1.0f : 0.0f);
            if (v.threshAuto && qmix::threshIsAuto (v.threshPos)) proc.setBandParam (band, "thresh", 0.6666667f);
        }
        else if (r >= 610 && r < 613) proc.setBandParam (band, "attack", 0.25f * (r - 609));
        else if (r >= 620 && r < 623) proc.setBandParam (band, "release", 0.25f * (r - 619));
        else if (r >= 630 && r < 643)
        {
            const char* id = r == 630 ? "spec" : r == 631 ? "spectilt" : r == 640 ? "scext" : r == 641 ? "scfilt" : "scaud";
            if (r >= 641) toggleManual (band, id);
            else proc.setBandParam (band, id, proc.apvts.getRawParameterValue (QmixProcessor::bandId (band, id))->load() > 0.5f ? 0.0f : 1.0f);
            panel.repaint();
        }
        else if (r >= 340 && r < 400) proc.setBandParam (band, "spk", (float) (r - 340));
        else if (r >= 300 && r < 340) proc.setBandParam (band, "place", (float) (r - 300));
        else if (r >= 400 && r < 405)
        {
            const int pi = proc.paramIndexOf (QmixProcessor::bandId (band, ids[r - 400]));
            proc.learnParam = pi;
        }
        else if (r == 500) proc.setBandParam (band, "on", v.on ? 0.0f : 1.0f);
        else if (r == 501) { proc.deleteBand (band); selectBand (-1); }
        else if (r == 502) { toggleDynamic (band, qmix::dynActive (v.dyn, v.type, v.range)); panel.resized(); resized(); }
    });
}

void QmixEditor::showParamMidiMenu (RangedAudioParameter* p, const String& title)
{
    const int pi = proc.paramIndexOf (dynamic_cast<AudioProcessorParameterWithID*> (p) != nullptr ? dynamic_cast<AudioProcessorParameterWithID*> (p)->paramID : String());
    if (pi < 0) return;
    const int cc = proc.ccForParam (pi);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoMidi, cAccent, title, cc >= 0 ? "MIDI CC " + String (cc) : String ("No MIDI CC"));
    m.addItem (1, "MIDI Learn", true, proc.learnParam.load() == pi);
    if (cc >= 0) m.addItem (2, "Clear MIDI");
    if (proc.learnParam.load() >= 0) m.addItem (3, "Cancel MIDI Learn");
    m.showMenuAsync (menuAt(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
    });
}

void QmixEditor::showMainMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    QmixMenu::addHeader (m, fonts, QmixMenu::icoEq, cAccent, "QMix", "Parametric EQ  v" + String (JucePlugin_VersionString));
    PopupMenu pres, an, rg, midi, size, gl;
    const auto& fp = QmixProcessor::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) pres.addItem (1 + i, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
    pres.addSeparator();
    pres.addItem (90, "Save Preset...");
    pres.addItem (91, "Load Preset...");
    static const char* an3[3] = { "Off", "Post EQ", "Pre + Post EQ" };
    for (int i = 0; i < 3; ++i) an.addItem (100 + i, an3[i], true, proc.analyzerMode.load() == i);
    static const char* rg4[4] = { "6 dB", "12 dB", "24 dB", "30 dB" };
    for (int i = 0; i < 4; ++i) rg.addItem (110 + i, String::charToString (0xB1) + " " + rg4[i], true, proc.rangeIdx.load() == i);
    midi.addItem (120, "Right-click a knob to learn", false, false);
    if (proc.learnParam.load() >= 0) midi.addItem (121, "Cancel MIDI Learn");
    midi.addItem (122, "Clear All MIDI");
    for (int i = 0; i < 4; ++i) gl.addItem (140 + i, String ((i + 1) * 25) + " %", true, proc.glowIdx.load() == i);
    PopupMenu modes, qual;
    for (int i = 0; i < qmix::numModes; ++i) modes.addItem (150 + i, qmix::modeName (i), true, proc.phaseMode.load() == i);
    for (int i = 0; i < qmix::numLinearQualities; ++i) qual.addItem (160 + i, String (qmix::linearQualityName (i)) + (qmix::linearDynamics (i) ? "" : "  (No Dynamics)"), true, proc.lpQuality.load() == i);
    m.addSubMenu ("Presets", pres);
    m.addSubMenu ("Processing Mode", modes);
    PopupMenu flav;
    for (int i = 0; i < qmix::numFlavours; ++i) flav.addItem (170 + i, qmix::flavourName (i), true, proc.analogFlavour.load() == i);
    m.addSubMenu ("Analog Character", flav);
    m.addSubMenu ("Linear Phase Quality", qual);
    m.addSubMenu ("Analyzer", an);
    m.addSubMenu ("Display Range", rg);
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSubMenu ("Plugin Size", sizeKeeper.menu());
    m.addSubMenu ("Glow Intensity", gl);
    m.showMenuAsync (menuAt(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 1 && r < 90) { proc.loadFactoryPreset (r - 1); selectBand (-1); }
        else if (r == 90) savePreset();
        else if (r == 91) loadPreset();
        else if (r >= 100 && r < 103) proc.analyzerMode = r - 100;
        else if (r >= 110 && r < 114) { proc.rangeIdx = r - 110; display.rebuildCurves(); }
        else if (r == 121) proc.learnParam = -1;
        else if (r == 122) for (auto& x : proc.ccMap) x = -1;
        else if (sizeKeeper.handle (r)) {}
        else if (r >= 140 && r < 144) proc.glowIdx = r - 140;
        else if (r >= 150 && r < 150 + qmix::numModes) { proc.phaseMode = r - 150; display.rebuildCurves(); }
        else if (r >= 160 && r < 160 + qmix::numLinearQualities) { proc.lpQuality = r - 160; display.rebuildCurves(); }
        else if (r >= 170 && r < 170 + qmix::numFlavours) { proc.analogFlavour = r - 170; proc.phaseMode = qmix::analog; display.rebuildCurves(); }
        repaint(); display.repaint();
    });
}

// ------------------------------------------------------------------ anti-gel v2
void QmixEditor::useSoftwareRenderer()
{
    auto* peer = getPeer();
    if ((void*) peer != lastPeer) { lastPeer = (void*) peer; repaint(); }
    lastRendererCheck = nowS();
   #if JUCE_WINDOWS
    if (peer != nullptr)
    {
        int sw = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (sw < 0) sw = 0;
        if (peer->getCurrentRenderingEngine() != sw) peer->setCurrentRenderingEngine (sw);
    }
   #endif
}

void QmixEditor::trackHostWindow()
{
    hostLock.setLimits (kW, kH, kMaxW, kMaxH);
    hostLock.track (*this);
}

void QmixEditor::parentHierarchyChanged() { useSoftwareRenderer(); trackHostWindow(); }
void QmixEditor::visibilityChanged()      { useSoftwareRenderer(); if (isShowing()) repaint(); }

void QmixEditor::askRepaint (Rectangle<int> r)
{
    if (pendingSince <= 0.0) pendingSince = nowS();
    repaint (r);
}

// ------------------------------------------------------------------ 30 Hz
void QmixEditor::timerCallback()
{
    const double t = nowS();
    if ((void*) getPeer() != lastPeer || t - lastRendererCheck > 1.0) { useSoftwareRenderer(); trackHostWindow(); }
    sizeKeeper.tick();
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())                 // chien de garde
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // changements de réglages (souris, automation, MIDI) -> courbes + ligne d'état
    bool changed = false;
    int nhChanged = 0, nhLast = -1;      // plus de 2 bandes qui bougent dans la même image = changement de preset : pas de ligne d'état
    const int serial = proc.presetSerial.load(); const bool presetLoaded = serial != lastPresetSerial; lastPresetSerial = serial;
    const bool nhDirty0 = proc.presetDirty.load();
    const bool nhOther = std::abs (proc.outParam->load() - lastOut) > 0.005f || std::abs (proc.scaleParam->load() - lastScale) > 0.05f || std::abs (proc.colorParam->load() - lastColor) > 0.05f;
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const auto v = proc.bandValues (b);
        auto& o = lastVals[(size_t) b];
        const bool diff = v.used != o.used || v.on != o.on || v.type != o.type || v.slope != o.slope || v.place != o.place
                       || v.dyn != o.dyn || v.threshAuto != o.threshAuto || std::abs (v.thresh - o.thresh) > 0.01f || std::abs (v.range - o.range) > 0.005f
                       || std::abs (v.freq - o.freq) > 0.0005f * o.freq || std::abs (v.gain - o.gain) > 0.002f || std::abs (v.q - o.q) > 0.0005f * o.q;
        if (diff)
        {
            changed = true; ++nhChanged;
            if (v.used) nhLast = b;
            if (! v.used && b == selected) selectBand (-1);
            o = v;
        }
    }
    if (nhLast >= 0 && nhChanged <= 2) showStatus (bandSummary (nhLast));
    const float out = proc.outParam->load(), scl = proc.scaleParam->load();
    if (std::abs (out - lastOut) > 0.005f) { lastOut = out; if (nhChanged <= 2) showStatus ("OUTPUT  " + dbStr (out)); }
    const float col = proc.colorParam->load();
    const bool colLook = proc.phaseMode.load() == qmix::analog && proc.analogFlavour.load() != qmix::flavourClean;
    if (colorKnob.enabledLook != colLook) { colorKnob.enabledLook = colLook; colorKnob.repaint(); }
    if (lastColor >= 0 && std::abs (col - lastColor) > 0.05f)
        showStatus ("CONSOLE COLOR  " + String ((int) std::round (col)) + " %" + (colLook ? "  " + String (qmix::flavourName (proc.analogFlavour.load())).toUpperCase() : String ("  (ANALOG CRISP / VINTAGE)")));
    lastColor = col;
    if (std::abs (scl - lastScale) > 0.05f) { lastScale = scl; changed = true; showStatus ("GAIN SCALE  " + String ((int) std::round (scl)) + " %"); }
    const bool pw = proc.powerParam->load() > 0.5f;
    if (pw != lastPower) { lastPower = pw; changed = true; showStatus (pw ? "QMIX ON" : "QMIX BYPASSED"); }
    if (presetLoaded) { proc.presetDirty = nhDirty0; statusTime = -10.0; }                  // preset ou projet chargé : son nom tout de suite
    else if (nhChanged > 0 || nhOther) proc.presetDirty = true;                             // réglage touché (souris, automation, MIDI) : étoile
    if (proc.glowIdx.load() != lastGlow || proc.analyzerMode.load() != lastAnalyzer || proc.rangeIdx.load() != lastRange)
    {
        lastGlow = proc.glowIdx.load(); lastAnalyzer = proc.analyzerMode.load(); lastRange = proc.rangeIdx.load();
        changed = true; repaint();
    }
    // bandes dynamiques : la courbe suit le gain dynamique en direct
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const float dd = proc.dynDb[b].load();
        if (std::abs (dd - lastDyn[(size_t) b]) > 0.05f) { lastDyn[(size_t) b] = dd; changed = true; }
        const int zs = proc.zoneView[b].serial.load();
        if (zs != lastZones[(size_t) b]) { lastZones[(size_t) b] = zs; changed = true; }
    }
    const int chr = (int) proc.characterParam->load();
    if (chr != lastChar) { if (lastChar >= 0 && ! presetLoaded) showStatus ("CHARACTER  " + String (chr == 0 ? "CLEAN" : chr == 1 ? "SUBTLE" : "WARM")); lastChar = chr; repaint(); }
    const int modeNow = proc.phaseMode.load() * 1000 + (proc.engineQuality() + 1) * 100 + proc.lpQuality.load() * 10 + proc.analogFlavour.load();
    if (modeNow != lastMode) { lastMode = modeNow; changed = true; repaint(); }
    if (changed) { display.rebuildCurves(); panel.repaint(); if (panel.band() >= 0 && panel.wantsWidthChange()) resized(); askRepaint (getLocalBounds().removeFromBottom ((int) (70 * sc()))); }

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0)
        showStatus ("MIDI LEARN  " + proc.getParameters()[lp]->getName (40));
    static int lastLearned = -1;
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0 && ll != lastLearned)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + proc.getParameters()[pi]->getName (40));
    }

    // fondus : ligne d'état et interrupteur
    const float na = t - statusTime < 2.5 && status.isNotEmpty() ? 1.0f : 0.0f;       // ligne d'état sans fondu ; ensuite le nom revient, jamais d'écran vide
    if (std::abs (na - statusAlpha) > 0.001f || (na > 0.0f && status != lastStatusDrawn)) { statusAlpha = na; lastStatusDrawn = status; askRepaint (pill().expanded (4).toNearestInt()); }
    const float pg = pw ? jmin (1.0f, powerGlow + 0.45f) : jmax (0.0f, powerGlow - 0.28f);
    if (std::abs (pg - powerGlow) > 0.001f) { powerGlow = pg; askRepaint (powerRect().expanded (powerRect().getWidth()).toNearestInt()); }

    display.updateSpectrum();
    panel.tick();
    outKnob.tick(); scaleKnob.tick(); colorKnob.tick();
    pills.update();
}
