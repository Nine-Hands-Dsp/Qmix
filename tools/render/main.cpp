// Captures de l'interface de QMix (hors plugin) : tools/render
#include "PluginEditor.h"
#include <random>
using namespace juce;

static std::function<void(QmixEditor*)> gTick;
static float gNote = 0.0f;                                         // note tenue riche en harmoniques (capture de la bande spectrale)
static void tickEditor (QmixEditor* ed) { gTick (ed); }
static void runAudio (QmixProcessor& p, QmixEditor* ed, int blocks)
{
    AudioBuffer<float> buf (2, 512); MidiBuffer midi;
    static std::mt19937 rng (7); std::normal_distribution<float> nd (0.0f, 1.0f);
    static float b0 = 0, b1 = 0, b2 = 0, ph = 0, ph2 = 0;
    for (int k = 0; k < blocks; ++k)
    {
        for (int i = 0; i < 512; ++i)
        {
            const float w = nd (rng) * 0.05f;                       // bruit rose (Kellet, simplifié)
            b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
            float x = (b0 + b1 + b2 + w * 0.1848f) * 0.6f;
            ph += 110.0f / 48000.0f; ph2 += 2450.0f / 48000.0f;
            x += 0.08f * std::sin (MathConstants<float>::twoPi * ph) + 0.02f * std::sin (MathConstants<float>::twoPi * ph2);
            if (gNote > 0.0f) { static float pn = 0; pn += 329.63f / 48000.0f; pn -= std::floor (pn); float n = 0; for (int h = 1; h < 40; ++h) n += std::sin (MathConstants<float>::twoPi * pn * (float) h) / std::sqrt ((float) h); x = 0.25f * x + gNote * n; }
            buf.setSample (0, i, x); buf.setSample (1, i, x * 0.9f + nd (rng) * 0.004f);
        }
        p.processBlock (buf, midi);
        if (ed != nullptr && k % 2 == 0) tickEditor (ed);
    }
}

static void snap (Component& c, const String& name, float scale)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    File out = File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
    std::cout << "ecrit " << out.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")\n";
}

static double measureDb (const AudioBuffer<float>& y, int ch, double f, double fs)
{
    std::complex<double> h (0, 0);
    for (int n = 0; n < y.getNumSamples(); ++n) h += (double) y.getSample (ch, n) * std::polar (1.0, -2.0 * MathConstants<double>::pi * f * n / fs);
    return 20 * std::log10 (std::abs (h));
}

static AudioBuffer<float> impulseThrough (QmixProcessor& p, int N)
{
    AudioBuffer<float> warm (2, 512); MidiBuffer m;
    for (int k = 0; k < 60; ++k) { warm.clear(); p.processBlock (warm, m); }
    AudioBuffer<float> imp (2, N); imp.clear(); imp.setSample (0, 0, 1.0f); imp.setSample (1, 0, 1.0f);
    for (int s0 = 0; s0 < N; s0 += 512) { AudioBuffer<float> blk (imp.getArrayOfWritePointers(), 2, s0, 512); p.processBlock (blk, m); }
    return imp;
}

int main()
{
    gTick = [] (QmixEditor* e) { e->timerCallback(); };
    ScopedJuceInitialiser_GUI init;

    // 1. réponse analogique : écart au prototype analogique (bilinéaire vs apparié), jusqu'à 20 kHz
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        double worstB = 0, worstM = 0;
        struct C { int t; double f, g, q; int sl; };
        std::vector<C> cases;
        for (double f : { 1000.0, 5000.0, 10000.0, 14000.0, 18000.0 })
            for (double q : { 0.5, 1.0, 3.0 })
                for (double g : { -12.0, 6.0, 12.0 }) cases.push_back ({ qmix::bell, f, g, q, 3 });
        for (double f : { 3000.0, 8000.0, 12000.0 }) for (double g : { -9.0, 9.0 }) { for (int sl : { 6, 12, 24, 45, 96 }) { cases.push_back ({ qmix::highShelf, f, g, 1.0, sl }); cases.push_back ({ qmix::lowShelf, f, g, 1.0, sl }); } }
        for (double f : { 1000.0, 6000.0 }) for (int sl : { 3, 6, 12, 15, 24, 45, 96, 120 }) cases.push_back ({ qmix::bandPass, f, 0, 1.0, sl });
        for (double f : { 6000.0, 12000.0, 16000.0 }) for (int sl : { 3, 6, 10, 12, 15, 24, 45, 96 }) cases.push_back ({ qmix::highCut, f, 0, 1.0, sl });
        for (auto& c : cases)
        {
            const auto an = qmix::designAnalog (c.t, c.f, c.g, c.q, c.sl);
            const auto bi = qmix::design (c.t, c.f, c.g, c.q, c.sl, fs, qmix::zeroLatency);
            const auto ma = qmix::design (c.t, c.f, c.g, c.q, c.sl, fs, qmix::analog);
            for (double f = 20; f <= 20000; f *= 1.02)
            {
                const double ref = qmix::analogDb (an, f);
                if (ref < -40) continue;
                worstB = jmax (worstB, std::abs (qmix::responseDb (bi, f, fs) - ref));
                worstM = jmax (worstM, std::abs (qmix::responseDb (ma, f, fs) - ref));
            }
        }
        std::cout << "fs " << fs << " : ecart max au prototype analogique  bilineaire " << worstB << " dB  |  Analog " << worstM << " dB\n";
    }
    // pire cas détaillé : cloche 15 kHz +12 dB Q 2 à 44,1 kHz
    {
        const auto an = qmix::designAnalog (qmix::bell, 15000, 12, 2, 3);
        const auto bi = qmix::design (qmix::bell, 15000, 12, 2, 3, 44100.0, qmix::zeroLatency);
        const auto ma = qmix::design (qmix::bell, 15000, 12, 2, 3, 44100.0, qmix::analog);
        for (double f : { 10000.0, 13000.0, 15000.0, 17000.0, 20000.0 })
            std::cout << "  cloche 15k +12 Q2 @44.1k, " << f << " Hz : analogique " << qmix::analogDb (an, f) << "  bilineaire " << qmix::responseDb (bi, f, 44100.0) << "  Analog " << qmix::responseDb (ma, f, 44100.0) << "\n";
    }

    // 0. banc d'essai CPU (48 kHz, blocs de 512, stéréo, 10 s de bruit)
    {
        auto bench = [] (const char* name, std::function<void (QmixProcessor&)> setup)
        {
            QmixProcessor q; q.setPlayConfigDetails (2, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512);
            setup (q);
            AudioBuffer<float> b (2, 512); MidiBuffer m; Random r (3);
            for (int k = 0; k < 100; ++k) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, r.nextFloat() * 0.5f - 0.25f); q.processBlock (b, m); }
            Thread::sleep (400);
            const int blocks = 48000 * 10 / 512;
            const double t0 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < blocks; ++k)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, r.nextFloat() * 0.5f - 0.25f);
                if (k % 8 == 0) if (auto* pf = q.apvts.getParameter ("b3_freq")) pf->setValueNotifyingHost (0.3f + 0.4f * (float) ((k / 8) % 2));   // automation
                q.processBlock (b, m);
            }
            const double ms = Time::getMillisecondCounterHiRes() - t0;
            std::cout << "BENCH " << name << " : " << ms / 100.0 << " % d'un coeur (10 s d'audio en " << ms << " ms)\n";
        };
        auto bells = [] (QmixProcessor& q, int mode, int fl, bool dyn)
        {
            q.phaseMode = mode; q.analogFlavour = fl;
            for (int b = 0; b < 24; ++b) { const int i = q.createBand (40.0f * std::pow (1.3f, (float) b), (b % 2 ? 3.0f : -3.0f), qmix::bell);
                                           if (dyn) { q.setBandParam (i, "dyn", 1.0f); q.setBandParam (i, "dynauto", 1.0f); q.setBandParam (i, "thresh", (float) qmix::threshPosFromDb (-40.0)); q.setBandParam (i, "range", -6.0f); } }
        };
        bench ("24 cloches Zero Latency", [&] (QmixProcessor& q) { bells (q, 0, 0, false); });
        bench ("24 cloches Analog Clean", [&] (QmixProcessor& q) { bells (q, 1, 0, false); });
        bench ("24 cloches Analog Crisp + COLOR", [&] (QmixProcessor& q) { bells (q, 1, 1, false); });
        bench ("24 cloches dynamiques Analog", [&] (QmixProcessor& q) { bells (q, 1, 0, true); });
        bench ("24 plateaux 96 dB/oct Analog", [&] (QmixProcessor& q) { bells (q, 1, 0, false); for (int b = 0; b < 24; ++b) { q.setBandParam (b, "type", (float) (b % 2 ? qmix::lowShelf : qmix::highShelf)); q.setBandParam (b, "slope", (float) qmix::slopePosFromDb (96.0)); } });
        bench ("24 plateaux dynamiques 24 dB/oct Analog", [&] (QmixProcessor& q) { bells (q, 1, 0, true); for (int b = 0; b < 24; ++b) { q.setBandParam (b, "type", (float) (b % 2 ? qmix::lowShelf : qmix::highShelf)); q.setBandParam (b, "slope", (float) qmix::slopePosFromDb (24.0)); } });
        bench ("4 coupes 96 dB/oct + 20 cloches M/S Analog", [&] (QmixProcessor& q) { bells (q, 1, 0, false); for (int b = 0; b < 4; ++b) { q.setBandParam (b, "type", (float) qmix::lowCut); q.setBandParam (b, "slope", (float) qmix::slopePosFromDb (96.0)); }
                                                                                    for (int b = 4; b < 24; ++b) q.setBandParam (b, "place", (float) (b % 2 ? qmix::mid : qmix::side)); });
        bench ("24 cloches Linear Phase Medium", [&] (QmixProcessor& q) { bells (q, 2, 0, false); });
        bench ("24 cloches dynamiques Linear Phase Medium", [&] (QmixProcessor& q) { bells (q, 2, 0, true); });
        bench ("24 cloches dynamiques Linear Phase High", [&] (QmixProcessor& q) { bells (q, 2, 0, true); q.lpQuality = 2; });
        bench ("24 cloches Linear Phase Maximum", [&] (QmixProcessor& q) { bells (q, 2, 0, false); q.lpQuality = 4; });
    }

    // 0 ter. sauts de réglages extrêmes : crête mesurée / gain théorique
    for (int noRamp = 0; noRamp < 1; ++noRamp)
        for (int mode : { 0, 1 })
            for (int type : { (int) qmix::bell, (int) qmix::lowCut, (int) qmix::highShelf, (int) qmix::notch })
            {
                QmixProcessor q; q.setPlayConfigDetails (2, 2, 44100.0, 256); q.prepareToPlay (44100.0, 256); q.phaseMode = mode;
                const int b = q.createBand (100.0f, 30.0f, type); q.setBandParam (b, "q", 40.0f); q.setBandParam (b, "slope", (float) qmix::slopePosFromDb (96.0));
                Random r (5); AudioBuffer<float> buf (2, 256); MidiBuffer m; double peak = 0;
                for (int k = 0; k < 44100 * 10 / 256; ++k)
                {
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) buf.setSample (c, i, (r.nextFloat() - 0.5f) * 0.5f);
                    if (k % 20 == 0) { q.setBandParam (b, "freq", (k / 20) % 2 ? 10000.0f : 60.0f); q.setBandParam (b, "q", (k / 40) % 2 ? 40.0f : 0.3f); }
                    q.processBlock (buf, m);
                    for (int i = 0; i < 256; ++i) peak = jmax (peak, (double) std::abs (buf.getSample (0, i)));
                }
                double mx = -200;
                for (double qq : { 40.0, 0.3 }) for (double f = 20; f < 20000; f *= 1.005) for (double fc : { 60.0, 10000.0 })
                    mx = jmax (mx, qmix::analogDb (qmix::designAnalog (type, fc, 30.0, qq, 8), f));
                std::cout << "SAUTS " << "(rampe)" << " " << qmix::modeName (mode) << " " << qmix::typeName (type) << " : crete " << Decibels::gainToDecibels (peak) << " dBFS (gain max des reglages " << mx << " dB)\n";
            }

    // 0 bis. essai de robustesse : réglages aléatoires à chaque bloc, tous modes, 60 s de bruit
    for (int mode = 0; mode < 3; ++mode)
    {
        QmixProcessor q; q.setPlayConfigDetails (2, 2, 44100.0, 256); q.prepareToPlay (44100.0, 256);
        q.phaseMode = mode;
        Random r (11 + mode); AudioBuffer<float> b (2, 256); MidiBuffer m;
        for (int i = 0; i < 24; ++i) q.createBand (20.0f + r.nextFloat() * 20000.0f, 0.0f, r.nextInt (qmix::numTypes));
        double peak = 0; bool bad = false;
        for (int k = 0; k < 44100 * 60 / 256; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, (r.nextFloat() - 0.5f) * 0.5f);
            if (k % 3 == 0)
            {
                const int band = r.nextInt (24);
                for (auto* id : { "freq", "gain", "q", "slope", "place", "type", "dyn", "thresh", "range", "on", "dynauto", "attack", "release" })
                    if (r.nextFloat() < 0.3f) if (auto* pp = q.apvts.getParameter (QmixProcessor::bandId (band, id))) pp->setValueNotifyingHost (r.nextFloat());
                if (k % 300 == 0) { q.analogFlavour = r.nextInt (3); if (auto* cp = q.apvts.getParameter ("color")) cp->setValueNotifyingHost (r.nextFloat()); }
            }
            q.processBlock (b, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) { const float v = b.getSample (c, i); if (! std::isfinite (v)) bad = true; peak = jmax (peak, (double) std::abs (v)); }
            if (mode == 2 && k % 50 == 0) Thread::sleep (1);
            if (mode == 2 && k % 1500 == 1499) q.lpQuality = r.nextInt (qmix::numLinearQualities);
        }
        std::cout << "ROBUSTESSE mode " << qmix::modeName (mode) << " : " << (bad ? "NaN/Inf !" : "aucun NaN ni Inf") << " (crete " << Decibels::gainToDecibels (peak) << " dBFS avec gains et Q aleatoires jusqu'aux extremes)\n";
    }

    QmixProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    // 2. mode Analog : réponse mesurée = courbe affichée
    {
        p.phaseMode = qmix::analog;
        p.loadFactoryPreset (0);
        const int b = p.createBand (12000.0f, 8.0f, qmix::bell); p.setBandParam (b, "q", 2.0f);
        const int c = p.createBand (120.0f, 0.0f, qmix::lowCut); p.setBandParam (c, "slope", (float) qmix::slopePosFromDb (30.0)); p.setBandParam (c, "q", 1.5f);
        auto y = impulseThrough (p, 1 << 15);
        double worst = 0;
        for (double f : { 60.0, 120.0, 1000.0, 8000.0, 12000.0, 16000.0, 20000.0 })
        {
            double expect = 0;
            for (int bb = 0; bb < qmix::kNumBands; ++bb) { auto v = p.bandValues (bb); if (v.used) expect += qmix::responseDb (qmix::design (v.type, v.freq, v.gain, v.q, v.slope, 48000.0, qmix::analog), f, 48000.0); }
            worst = jmax (worst, std::abs (measureDb (y, 0, f, 48000.0) - expect));
        }
        std::cout << "Analog : ecart mesure / courbe " << worst << " dB\n";
    }

    // 2 ter. projets d'avant 1.3.0 : conversion de l'ancienne convention de Q / tilt / pente des cloches
    {
        p.loadFactoryPreset (0);
        const int b0 = p.createBand (1000.0f, -6.0f, qmix::bell);
        const int b1 = p.createBand (900.0f, -3.0f, qmix::tiltShelf);
        const int b2 = p.createBand (80.0f, 0.0f, qmix::lowCut);
        MemoryBlock mb; p.getStateInformation (mb);
        auto xml = AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        auto t = ValueTree::fromXml (*xml); t.removeProperty ("qfmt", nullptr);
        for (int bb : { b0, b1, b2 }) for (auto c : t) if (c["id"].toString() == QmixProcessor::bandId (bb, "thresh")) c.setProperty ("value", -24.0f, nullptr);
        auto setv = [&] (const String& id, float v) { for (auto c : t) if (c["id"].toString() == id) c.setProperty ("value", v, nullptr); };
        setv (QmixProcessor::bandId (b0, "q"), 1.0f); setv (QmixProcessor::bandId (b0, "slope"), 3.0f);
        setv (QmixProcessor::bandId (b1, "q"), 0.7071f); setv (QmixProcessor::bandId (b2, "q"), 0.7071f); setv (QmixProcessor::bandId (b2, "slope"), 3.0f);
        setv (QmixProcessor::bandId (b0, "dyn"), 0.0f);
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*t.createXml(), old);
        p.setStateInformation (old.getData(), (int) old.getSize());
        auto v0 = p.bandValues (b0), v1 = p.bandValues (b1), v2 = p.bandValues (b2);
        std::cout << "MIGRATION cloche q " << v0.q << " pente " << v0.slope << " dyn " << v0.dyn << " | tilt gain " << v1.gain << " q " << v1.q
                  << " | coupe q " << v2.q << " pente " << v2.slope << "\n";
        // preset utilisateur ancien format (valeurs normalisées, 8 formes)
        auto pt = p.savePresetTree(); pt.removeProperty ("qfmt", nullptr);
        pt.setProperty (QmixProcessor::bandId (b1, "type"), 1.0f, nullptr);         // ancienne normalisation : 7/7 = Tilt Shelf
        p.loadPresetTree (pt, "old");
        std::cout << "MIGRATION preset : forme bande 2 = " << qmix::typeName (p.bandValues (b1).type) << ", q cloche " << p.bandValues (b0).q << "\n";
    }

    // 2 quater. format 3 (avant 1.4.0) : plateaux, tilt et passe-bande gardent leur son ; Q et pente convertis
    {
        double worst = 0;
        for (int type : { (int) qmix::lowShelf, (int) qmix::highShelf, (int) qmix::tiltShelf }) for (float qOld : { 0.5f, 1.0f, 2.0f })
        {
            p.loadFactoryPreset (0);
            const int bb = p.createBand (900.0f, 7.0f, type); p.setBandParam (bb, "q", qOld); p.setBandParam (bb, "slope", 0.55f);
            MemoryBlock mb; p.getStateInformation (mb);
            auto t = ValueTree::fromXml (*AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())); t.setProperty ("qfmt", 3, nullptr);
            auto pt = p.savePresetTree(); pt.setProperty ("qfmt", 3, nullptr);
            MemoryBlock old; AudioProcessor::copyXmlToBinary (*t.createXml(), old);
            for (int way = 0; way < 2; ++way)
            {
                if (way == 0) p.setStateInformation (old.getData(), (int) old.getSize()); else p.loadPresetTree (pt, "old");
                const auto v = p.bandValues (bb);
                const auto d = qmix::designAnalog (v.type, v.freq, v.gain, v.q, v.slope);
                for (double f = 30; f < 18000; f *= 1.2)
                {
                    // ancien plateau : une section, Q classique = Q affiché / racine de 2
                    const double A = std::pow (10.0, (type == qmix::tiltShelf ? 14.0 : 7.0) / 40.0), sA = std::sqrt (A), w = f / 900.0; const std::complex<double> j (0, w);
                    const double k = 1.0 / (qOld * qmix::kQScale);
                    const auto hi = A * (A * j * j + sA * k * j + 1.0) / (j * j + sA * k * j + A);
                    const auto lo = A * (j * j + sA * k * j + A) / (A * j * j + sA * k * j + 1.0);
                    const double ref = 20 * std::log10 (std::abs (type == qmix::lowShelf ? lo : hi)) - (type == qmix::tiltShelf ? 7.0 : 0.0);
                    worst = jmax (worst, std::abs (qmix::analogDb (d, f) - ref));
                }
            }
        }
        std::cout << "MIGRATION 1.4.0 : ecart max des anciens plateaux " << worst << " dB\n";
    }

    // 2 quater bis. format 4 (avant 1.5.0) : ancien seuil Auto -> manuel à -20,5 dB ; seuil manuel gardé ; bandes sans dynamique -> Auto ; mode et résolution repris
    {
        p.loadFactoryPreset (0);
        const int a = p.createBand (500.0f, 0.0f, qmix::bell), b = p.createBand (900.0f, 0.0f, qmix::bell), c = p.createBand (2000.0f, 3.0f, qmix::bell);
        for (int x : { a, b }) p.setBandParam (x, "range", -8.0f);
        for (int x : { a, b, c }) p.setBandParam (x, "dynauto", 1.0f);
        p.setBandParam (a, "thresh", 1.0f); p.setBandParam (b, "thresh", (float) qmix::threshPosFromDb (-33.0));
        MemoryBlock mb; p.getStateInformation (mb); auto t = ValueTree::fromXml (*AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()));
        t.setProperty ("qfmt", 4, nullptr); t.setProperty ("mode", 2, nullptr); t.setProperty ("lpQuality", 2, nullptr);
        for (int k = t.getNumChildren(); --k >= 0;) if (t.getChild (k)["id"].toString().startsWith ("proc")) t.removeChild (k, nullptr);
        auto pt = p.savePresetTree(); pt.setProperty ("qfmt", 4, nullptr);
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*t.createXml(), old);
        for (int way = 0; way < 2; ++way)
        {
            if (way == 0) p.setStateInformation (old.getData(), (int) old.getSize()); else p.loadPresetTree (pt, "old");
            std::cout << "MIGRATION 1.5.0 " << (way == 0 ? "projet" : "preset") << " :"; for (int x : { a, b, c }) { const auto v = p.bandValues (x); std::cout << "  " << (v.threshAuto ? "Auto" : "manuel") << " " << v.thresh; }
            std::cout << "  mode " << p.phaseMode.load() << " resolution " << p.lpQuality.load() << "\n";
        }
        p.phaseMode = qmix::analog; p.lpQuality = 1;
    }

    // 2 quinquies. toutes les formes et pentes au hasard, réglages qui bougent : jamais de saut ni de valeur folle
    {
        std::mt19937 rg (11); std::uniform_real_distribution<float> U (0.0f, 1.0f); Random nr (5);
        for (int mode : { (int) qmix::zeroLatency, (int) qmix::analog })
        {
            float peak = 0, byType[qmix::numTypes] = {}; bool ok = true; String worstAt;
            QmixProcessor q; q.setPlayConfigDetails (2, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512); q.phaseMode = mode;
            const int bb = q.createBand (1000.0f, 6.0f, 0);
            AudioBuffer<float> x (2, 512); MidiBuffer m;
            for (int k = 0; k < 6000; ++k)
            {
                if (k % 6 == 0) { q.setBandParam (bb, "type", (float) ((k / 6) % qmix::numTypes)); q.setBandParam (bb, "freq", 10.0f * std::pow (3000.0f, U (rg))); q.setBandParam (bb, "gain", -12.0f + 24.0f * U (rg)); q.setBandParam (bb, "q", 0.025f * std::pow (160.0f, U (rg))); }
                q.setBandParam (bb, "slope", U (rg));
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) x.setSample (c, i, nr.nextFloat() * 0.2f - 0.1f);
                q.processBlock (x, m);
                const float pk = x.getMagnitude (0, 512); if (! std::isfinite (pk)) ok = false; if (pk > peak) { const auto v = q.bandValues (bb); worstAt = "bloc " + String (k % 6) + " " + qmix::typeName (v.type) + " " + String (v.freq, 0) + " Hz " + String (v.gain, 1) + " dB Q " + String (v.q, 3) + " pente " + String (v.slope, 1); } peak = jmax (peak, pk); auto& bt = byType[(k / 6) % qmix::numTypes]; bt = jmax (bt, pk);
            }
            std::cout << "ROBUSTESSE mode " << mode << " : " << (ok ? "ok" : "VALEUR NON FINIE") << ", crete " << Decibels::gainToDecibels (peak) << " dB (entree -20) ; pire : " << worstAt << " ; par forme :"; for (float v : byType) std::cout << " " << roundToInt (Decibels::gainToDecibels (v)); std::cout << "\n";
        }
    }

    // 3. phase linéaire : latence, symétrie, module = prototype analogique (y compris Mid/Side)
    {
        p.phaseMode = qmix::linearPhase; p.lpQuality = 1;
        p.loadFactoryPreset (0);
        const int b = p.createBand (12000.0f, 8.0f, qmix::bell); p.setBandParam (b, "q", 2.0f);
        const int c = p.createBand (300.0f, -6.0f, qmix::bell); p.setBandParam (c, "place", (float) qmix::side);
        p.prepareToPlay (48000.0, 512);
        AudioBuffer<float> warm (2, 512); MidiBuffer m;
        for (int k = 0; k < 200; ++k) { warm.clear(); p.processBlock (warm, m); Thread::sleep (1); }
        const int N = 1 << 15;
        AudioBuffer<float> imp (2, N); imp.clear(); imp.setSample (0, 0, 1.0f); imp.setSample (1, 0, 0.0f);   // impulsion à gauche seulement
        for (int s0 = 0; s0 < N; s0 += 512) { AudioBuffer<float> blk (imp.getArrayOfWritePointers(), 2, s0, 512); p.processBlock (blk, m); }
        int peak = 0; float pv = 0; for (int n = 0; n < N; ++n) if (std::abs (imp.getSample (0, n)) > pv) { pv = std::abs (imp.getSample (0, n)); peak = n; }
        double asym = 0; for (int k = 1; k < 3000; ++k) asym = jmax (asym, (double) std::abs (imp.getSample (0, peak + k) - imp.getSample (0, peak - k)));
        std::cout << "Linear Phase : latence annoncee " << p.getLatencySamples() << " (attendue " << qmix::linearLatency (1, 48000.0) << "), pic a " << peak << ", asymetrie max " << asym << "\n";
        // L in -> L out = ½(Hm+Hs)Hstereo ; L in -> R out = ½(Hm−Hs)Hstereo
        const auto bell = qmix::designAnalog (qmix::bell, 12000, 8, 2, 1), sideB = qmix::designAnalog (qmix::bell, 300, -6, 1, 1);
        double worst = 0;
        for (double f : { 100.0, 300.0, 1000.0, 8000.0, 12000.0, 16000.0 })
        {
            const double hs = std::sqrt (qmix::analogMag2 (sideB, f)), hb = std::sqrt (qmix::analogMag2 (bell, f));
            const double eLL = 20 * std::log10 (0.5 * (1 + hs) * hb), eRL = 20 * std::log10 (std::abs (0.5 * (1 - hs)) * hb + 1e-12);
            const double mLL = measureDb (imp, 0, f, 48000.0), mRL = measureDb (imp, 1, f, 48000.0);
            worst = jmax (worst, std::abs (mLL - eLL));
            std::cout << "  " << f << " Hz : L->L " << mLL << " (cible " << eLL << ")   L->R " << mRL << " (cible " << eRL << ")\n";
        }
        std::cout << "Linear Phase : ecart max L->L " << worst << " dB\n";
    }

    // 3 bis. Linear Phase : un réglage bougé en continu, une dynamique qu'on coupe et qu'on remet : aucun clic (sinus 1 kHz, tout ce qui sort hors de 700-1300 Hz)
    {
        for (int kind = 0; kind < 3; ++kind)
        {
            QmixProcessor q; q.setPlayConfigDetails (2, 2, 48000.0, 256); q.phaseMode = qmix::linearPhase; const int b = q.createBand (1000.0f, 6.0f, qmix::bell); if (kind > 0) q.setBandParam (b, "range", -12.0f);
            q.prepareToPlay (48000.0, 256); AudioBuffer<float> x (2, 256); MidiBuffer m; const int N = 48000 * 4; std::vector<float> y; y.reserve ((size_t) N); double ph = 0;
            for (int k = 0; k < N / 256; ++k)
            {
                if (kind == 0) q.setBandParam (b, "gain", 6.0f + 6.0f * std::sin ((float) k * 0.1f));
                if (kind == 2 && k % 60 == 0) q.setBandParam (b, "dyn", (k / 60) % 2 ? 0.0f : 1.0f);
                for (int i = 0; i < 256; ++i) { const float v = (float) (0.25 * std::sin (ph)); ph += 2 * MathConstants<double>::pi * 1000.0 / 48000.0; x.setSample (0, i, v); x.setSample (1, i, v); }
                q.processBlock (x, m); for (int i = 0; i < 256; ++i) y.push_back (x.getSample (0, i)); Thread::sleep (2);
            }
            double worst = -200;                                              // énergie hors bande par tranches de 1024 (fenêtre de Hann)
            dsp::FFT fft (10); for (int a = 48000; a + 1024 < N; a += 512) { std::vector<float> f (2048, 0.0f); for (int i = 0; i < 1024; ++i) f[(size_t) i] = y[(size_t) (a + i)] * (float) (0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * i / 1024)); fft.performFrequencyOnlyForwardTransform (f.data()); double in = 1e-20, out = 1e-20; for (int j = 1; j < 512; ++j) { const double e = (double) f[(size_t) j] * f[(size_t) j]; (j > 14 && j < 29 ? in : out) += e; } worst = jmax (worst, 10 * std::log10 (out / in)); }
            std::cout << "LINEAR sans clic, " << (kind == 0 ? "gain en mouvement" : kind == 1 ? "dynamique fixe" : "dynamique coupee / remise") << " : hors bande " << worst << " dB\n";
        }
    }

    // 4. bande dynamique : niveau (sinus, bruit), seuil Auto et marche de niveau, mesurés
    {
        auto setup = [&] (bool autoT, double thr) { p.phaseMode = qmix::analog; p.prepareToPlay (48000.0, 512); p.loadFactoryPreset (0); const int b = p.createBand (1000.0f, 0.0f, qmix::bell);
            p.setBandParam (b, "dyn", 1.0f); p.setBandParam (b, "dynauto", autoT ? 0.0f : 1.0f); p.setBandParam (b, "thresh", (float) qmix::threshPosFromDb (thr)); p.setBandParam (b, "range", -22.5f); return b; };
        auto run = [&] (std::vector<float>& in) { std::vector<float> out (in.size()); MidiBuffer m; AudioBuffer<float> x (2, 512);
            for (size_t o = 0; o < in.size(); o += 512) { const int n = (int) std::min<size_t> (512, in.size() - o); x.setSize (2, n, false, false, true); for (int i = 0; i < n; ++i) { x.setSample (0, i, in[o + (size_t) i]); x.setSample (1, i, in[o + (size_t) i]); } p.processBlock (x, m); for (int i = 0; i < n; ++i) out[o + (size_t) i] = x.getSample (0, i); } return out; };
        auto noise = [] (double rms, size_t n, uint32_t s) { std::vector<float> b (n); for (auto& v : b) { double g = 0; for (int k = 0; k < 6; ++k) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; g += s / 4294967296.0 - 0.5; } v = (float) (g * rms * std::sqrt (2.0)); } return b; };
        auto sine = [] (double rms, size_t n) { std::vector<float> b (n); for (size_t i = 0; i < n; ++i) b[i] = (float) (rms * std::sqrt (2.0) * std::sin (2 * MathConstants<double>::pi * 1000.0 * (double) i / 48000.0)); return b; };
        auto rmsdb = [] (const std::vector<float>& v, size_t a, size_t n) { double s = 0; for (size_t i = a; i < a + n; ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) n + 1e-30); };
        for (int mode = 0; mode < 3; ++mode)
        {   std::cout << (mode == 0 ? "  dynamique, sinus, seuil -63 dB :" : mode == 1 ? "  dynamique, sinus, seuil Auto :" : "  dynamique, bruit, seuil -63 dB :");
            for (double lev = -90.0; lev <= 0.0; lev += 5.0) { setup (mode == 1, -63.0); const size_t N = 48000 * 16 / 10; auto in = mode == 2 ? noise (Decibels::decibelsToGain (lev), N, 7) : sine (Decibels::decibelsToGain (lev), N); auto out = run (in); const size_t st = 48000 * 6 / 10; std::cout << " " << lev << ":" << String (rmsdb (out, st, N - st) - rmsdb (in, st, N - st), 2); }
            std::cout << "\n"; }
        {   // marche -80 -> -30 -> -80 dBFS au sinus 1 kHz, gain par detection synchrone sur 10 ms
            setup (false, -63.0); const size_t N = (size_t) (48000 * 3.5); auto in = sine (1.0, N); for (size_t i = 0; i < N; ++i) { const double t = (double) i / 48000.0; in[i] *= (float) Decibels::decibelsToGain (t < 1 || t >= 2 ? -80.0 : -30.0); }
            auto out = run (in); auto amp = [] (const std::vector<float>& v, size_t a) { double si = 0, co = 0; for (size_t i = a; i < a + 480; ++i) { const double w = 2 * MathConstants<double>::pi * 1000.0 * (double) i / 48000.0; si += v[i] * std::sin (w); co += v[i] * std::cos (w); } return std::sqrt (si * si + co * co); };
            std::cout << "  dynamique, marche :"; for (double t = 0.98; t < 2.5; t += 0.01) { const size_t a = (size_t) (t * 48000); std::cout << " " << String (20 * std::log10 ((amp (out, a) + 1e-20) / (amp (in, a) + 1e-20)), 2); } std::cout << "\n";
        }
    }

    // 4 bis. caractère du mode Analog : largeur des cloches selon le gain, plateaux, et mesure = courbe
    for (int fl = 0; fl < qmix::numFlavours; ++fl)
    {
        std::cout << "Analog " << qmix::flavourName (fl) << " :";
        for (double g : { 3.0, 9.0, 18.0 })
        {
            const auto d = qmix::design (qmix::bell, 1000, g, 1.0, 3, 48000.0, qmix::analog, nullptr, false, fl);
            double lo = 0, hi = 0;
            for (double f = 30; f < 20000; f *= 1.002) { const double v = qmix::responseDb (d, f, 48000.0); if (v > g * 0.5) { if (lo == 0) lo = f; hi = f; } }
            std::cout << "  cloche Q1 " << g << " dB -> " << std::log2 (hi / lo) << " oct";
        }
        const auto sh = qmix::design (qmix::lowShelf, 100, 12, 0.7071, 12, 48000.0, qmix::analog, nullptr, false, fl);
        double mn = 0; for (double f = 100; f < 3000; f *= 1.01) mn = jmin (mn, qmix::responseDb (sh, f, 48000.0));
        std::cout << "  | plateau bas +12 dB : creux " << mn << " dB\n";
    }
    {
        p.phaseMode = qmix::analog; p.prepareToPlay (48000.0, 512);
        if (auto* cp = p.apvts.getParameter ("color")) cp->setValueNotifyingHost (0.0f);       // courbes seules (couleur coupée)
        for (int fl : { 1, 2 })
        {
            p.analogFlavour = fl;
            p.loadFactoryPreset (1);
            auto y = impulseThrough (p, 1 << 15);
            double worst = 0;
            for (double f : { 60.0, 250.0, 1000.0, 3200.0, 11000.0, 16000.0 })
            {
                double expect = 0;
                for (int bb = 0; bb < qmix::kNumBands; ++bb) { auto v = p.bandValues (bb); if (v.used) expect += qmix::responseDb (qmix::design (v.type, v.freq, v.gain, v.q, v.slope, 48000.0, qmix::analog, nullptr, false, fl), f, 48000.0); }
                worst = jmax (worst, std::abs (measureDb (y, 0, f, 48000.0) - expect));
            }
            std::cout << "Analog " << qmix::flavourName (fl) << " : ecart mesure / courbe " << worst << " dB\n";
        }
        p.analogFlavour = 0;
    }

    // 4 ter. couleur de console : harmoniques (sinus pur, égaliseur à plat)
    {
        p.phaseMode = qmix::analog; p.prepareToPlay (48000.0, 512); p.loadFactoryPreset (0);
        MidiBuffer m;
        auto harm = [&] (const AudioBuffer<float>& y, int start, int len, double f, int h)
        {
            std::complex<double> acc (0, 0);
            for (int nn = 0; nn < len; ++nn)
            {
                const double w = 0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * nn / (len - 1));
                acc += w * (double) y.getSample (0, start + nn) * std::polar (1.0, -2 * MathConstants<double>::pi * f * h * nn / 48000.0);
            }
            return std::abs (acc);
        };
        for (int fl : { 0, 1, 2 })
            for (float col : { 50.0f, 100.0f })
                for (auto [f, lev] : std::vector<std::pair<double, double>> { { 1000.0, -18.0 }, { 1000.0, -6.0 }, { 60.0, -12.0 } })
                {
                    p.analogFlavour = fl;
                    if (auto* cp = p.apvts.getParameter ("color")) cp->setValueNotifyingHost (col / 100.0f);
                    const int N = 48000; AudioBuffer<float> y (2, N);
                    const double a = Decibels::decibelsToGain (lev);
                    for (int nn = 0; nn < N; ++nn) { const float v = (float) (a * std::sin (2 * MathConstants<double>::pi * f * nn / 48000.0)); y.setSample (0, nn, v); y.setSample (1, nn, v); }
                    for (int s0 = 0; s0 < N; s0 += 512) { AudioBuffer<float> blk (y.getArrayOfWritePointers(), 2, s0, jmin (512, N - s0)); p.processBlock (blk, m); }
                    const double h1 = harm (y, 24000, 24000, f, 1), h2 = harm (y, 24000, 24000, f, 2), h3 = harm (y, 24000, 24000, f, 3), h5 = harm (y, 24000, 24000, f, 5);
                    std::cout << "  couleur " << qmix::flavourName (fl) << " " << col << " %, " << f << " Hz " << lev << " dBFS : H2 " << 20 * std::log10 (h2 / h1 + 1e-12)
                              << " dB, H3 " << 20 * std::log10 (h3 / h1 + 1e-12) << " dB, H5 " << 20 * std::log10 (h5 / h1 + 1e-12) << " dB\n";
                }
        p.analogFlavour = 0;
        if (auto* cp = p.apvts.getParameter ("color")) cp->setValueNotifyingHost (0.5f);
    }

    // 4 quater. menu des formes (icônes de courbe), dessiné hors fenêtre pour contrôle
    {
        std::unique_ptr<QmixEditor> ed (dynamic_cast<QmixEditor*> (p.createEditor()));
        const int W = 240, H = qmix::numTypes * 32 + 14;
        Image im (Image::ARGB, W * 2, H * 2, true);
        Graphics g (im); g.addTransform (AffineTransform::scale (2.0f));
        ed->menuLnf.drawPopupMenuBackground (g, W, H);
        for (int t = 0; t < qmix::numTypes; ++t)
            ed->menuLnf.drawPopupMenuItem (g, Rectangle<int> (0, 7 + t * 32, W, 32), false, true, t == qmix::lowCut, t == qmix::lowShelf, false,
                                           qmix::typeName (t), {}, nullptr, nullptr);
        File out = File::getCurrentWorkingDirectory().getChildFile ("qmix_shape_menu.png"); out.deleteFile();
        FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (im, os);
    }

    // 5. captures (notice, README de contrôle)
    p.phaseMode = qmix::analog; p.prepareToPlay (48000.0, 512);
    p.loadFactoryPreset (1);
    p.createBand (6200.0f, 0.0f, qmix::bell);
    p.setBandParam (4, "q", 3.0f); p.setBandParam (4, "dyn", 1.0f); p.setBandParam (4, "dynauto", 1.0f); p.setBandParam (4, "thresh", (float) qmix::threshPosFromDb (-42.0)); p.setBandParam (4, "range", -7.0f);
    p.analyzerMode = 2;
    {
        std::unique_ptr<QmixEditor> ed (dynamic_cast<QmixEditor*> (p.createEditor()));
        ed->setSize (960, 540);
        ed->selectBand (2);
        runAudio (p, ed.get(), 90);
        auto quiet = [&] { ed->statusTime = -10; ed->statusAlpha = 0; ed->display.hover = -1; };
        quiet(); snap (*ed, "qmix_overview.png", 2.0f);
        ed->showStatus (ed->bandSummary (2)); ed->statusAlpha = 1.0f; snap (*ed, "qmix_status.png", 2.0f);
        // plateau et passe-bande à pente réglable (contrôle visuel)
        const float s3 = p.bandValues (3).slopePos;
        p.setBandParam (3, "slope", (float) qmix::slopePosFromDb (48.0)); p.setBandParam (3, "gain", 9.0f); ed->selectBand (3); runAudio (p, ed.get(), 30); quiet(); snap (*ed, "qmix_shelf.png", 2.0f);
        p.setBandParam (3, "slope", s3); p.setBandParam (3, "gain", 2.0f);
        ed->selectBand (4); runAudio (p, ed.get(), 30); quiet(); ed->display.hover = 4; snap (*ed, "qmix_dyn.png", 2.0f);
        p.setBandParam (4, "dynauto", 0.0f); runAudio (p, ed.get(), 200); quiet(); snap (*ed, "qmix_dyn_auto.png", 2.0f); p.setBandParam (4, "dynauto", 1.0f);
        // side chain libre, puis bande spectrale sur une note tenue
        ed->panel.expert = true; ed->resized(); p.setBandParam (4, "dynauto", 1.0f); p.setBandParam (4, "scfilt", 1.0f); p.setBandParam (4, "sclow", 200.0f); p.setBandParam (4, "schigh", 1200.0f);
        runAudio (p, ed.get(), 60); quiet(); snap (*ed, "qmix_sidechain.png", 2.0f); p.setBandParam (4, "scfilt", 0.0f);
        gNote = 0.03f; p.setBandParam (4, "spec", 1.0f); p.setBandParam (4, "dynauto", 0.0f); p.setBandParam (4, "freq", 3000.0f); p.setBandParam (4, "q", 0.7f); p.setBandParam (4, "range", -8.0f); p.setBandParam (4, "thresh", 1.0f);
        runAudio (p, ed.get(), 150); quiet(); snap (*ed, "qmix_spectral.png", 2.0f);
        ed->panel.expert = false; ed->resized(); ed->selectBand (-1); runAudio (p, ed.get(), 20); quiet(); snap (*ed, "qmix_spectral_curve.png", 2.0f);
        gNote = 0.0f; ed->selectBand (4); p.setBandParam (4, "dynauto", 1.0f); p.setBandParam (4, "freq", 6200.0f); p.setBandParam (4, "q", 3.0f); p.setBandParam (4, "range", -7.0f);
        p.setBandParam (4, "spec", 0.0f); p.setBandParam (4, "scfilt", 0.0f); ed->panel.expert = false; ed->resized();
        p.phaseMode = qmix::linearPhase; p.prepareToPlay (48000.0, 512); ed->selectBand (-1); runAudio (p, ed.get(), 90); quiet(); snap (*ed, "qmix_linear.png", 2.0f); p.prepareToPlay (48000.0, 512);
        // même réglage, trois caractères (cloches à +4 / −4 dB et plateau bas +8 dB)
        p.phaseMode = qmix::analog; p.loadFactoryPreset (0); ed->selectBand (-1);
        p.createBand (90.0f, 8.0f, qmix::lowShelf); p.createBand (400.0f, -4.0f, qmix::bell); p.createBand (3000.0f, 4.0f, qmix::bell);
        for (int fl = 0; fl < qmix::numFlavours; ++fl)
        {
            p.analogFlavour = fl; runAudio (p, ed.get(), 12); quiet();
            snap (*ed, "qmix_flavour" + String (fl) + ".png", 2.0f);
        }
        p.analogFlavour = 0;
        p.phaseMode = qmix::zeroLatency; p.loadFactoryPreset (0); runAudio (p, ed.get(), 10); quiet(); snap (*ed, "qmix_empty.png", 2.0f);
    }
    return 0;
}
