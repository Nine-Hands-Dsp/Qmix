#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================

static const double kOldSlopes[9] = { 6, 12, 18, 24, 30, 36, 48, 72, 96 };   // anciens crans de pente (formats 1 et 2)

//------------------------------------------------------------------ textes des réglages (mêmes formats que l'affichage du plugin)
static String qmix_slopeText (float pos)
{
    const double db = qmix::slopeDbFromPos (pos);
    if (qmix::isBrickwall (db)) return "Brickwall";
    const double r = std::round (db);
    if (std::abs (db - r) < 0.05 && ((int) r % 6) == 0) return String ((int) r) + " dB/oct";
    return String (db, 1) + " dB/oct";
}
static float qmix_slopeFromText (const String& t)
{
    if (t.trim().startsWithIgnoreCase ("brick")) return 1.0f;
    return (float) qmix::slopePosFromDb (t.getDoubleValue());
}
static String qmix_threshText (float pos)
{
    if (qmix::threshIsAuto (pos)) return "Auto";
    return String (qmix::threshDbFromPos (pos), 1) + " dB";
}
static float qmix_threshFromText (const String& t)
{
    if (t.trim().startsWithIgnoreCase ("auto")) return 1.0f;
    return (float) qmix::threshPosFromDb (t.getDoubleValue());
}
static String qmix_pctText (float v)
{
    const double p = v * 100.0;
    if (p >= 99.995) return "100%";
    return String (p, p < 10.0 ? 2 : 1) + "%";
}

static NormalisableRange<float> logRange (float lo, float hi)
{
    return NormalisableRange<float> (lo, hi,
        [] (float a, float b, float v) { return a * std::pow (b / a, v); },
        [] (float a, float b, float x) { return std::log (x / a) / std::log (b / a); });
}

static String hzText (float v, int)
{
    if (v >= 1000.0f) return String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz";
    return String (v, v < 100.0f ? 1 : 0) + " Hz";
}

AudioProcessorValueTreeState::ParameterLayout QmixProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray types, slopes, places;
    for (int t = 0; t < qmix::numTypes; ++t) types.add (qmix::typeName (t));
    for (int p = 0; p < qmix::numPlacements; ++p) places.add (qmix::placementName (p));
    const auto dB = AudioParameterFloatAttributes().withLabel ("dB");

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "power", 1 }, "Power", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-36.0f, 36.0f, 0.01f), 0.0f, dB));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "color", 1 }, "Console Color", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "scale", 1 }, "Gain Scale", NormalisableRange<float> (0.0f, 200.0f, 0.1f), 100.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const String n = "Band " + String (b + 1) + " ";
        auto grp = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), "Band " + String (b + 1), "|");
        grp->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "used"), 1 }, n + "Used", false));
        grp->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "on"), 1 }, n + "Enabled", true));
        grp->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "type"), 1 }, n + "Shape", types, 0));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "freq"), 1 }, n + "Frequency", logRange (10.0f, 30000.0f), 1000.0f,
                                                              AudioParameterFloatAttributes().withStringFromValueFunction (hzText)));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "gain"), 1 }, n + "Gain", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f, dB));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "q"), 1 }, n + "Q", logRange (0.025f, 40.0f), 1.0f));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "slope"), 1 }, n + "Slope", NormalisableRange<float> (0.0f, 1.0f), 0.2f,
                                                              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return qmix_slopeText (v); })
                                                                                             .withValueFromStringFunction ([] (const String& t) { return qmix_slopeFromText (t); })));
        grp->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "place"), 1 }, n + "Stereo Placement", places, 0));
        grp->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "dyn"), 1 }, n + "Dynamic", true));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "thresh"), 1 }, n + "Threshold", NormalisableRange<float> (0.0f, 1.0f), 0.6666667f,
                                                              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return qmix_threshText (v); })
                                                                                             .withValueFromStringFunction ([] (const String& t) { return qmix_threshFromText (t); })));
        grp->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "dynauto"), 1 }, n + "Dynamics Auto", StringArray { "Dynamics Auto", "Dynamics Manual" }, 1));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "attack"), 1 }, n + "Attack", NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return qmix_pctText (v); })));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "release"), 1 }, n + "Release", NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return qmix_pctText (v); })));
        grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "range"), 1 }, n + "Dynamic Range", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f, dB));
        l.add (std::move (grp));
    }
    return l;
}

//==============================================================================
//  Phase linéaire : conception des RIF sur un fil d'arrière-plan
//==============================================================================
class QmixProcessor::FirDesigner : public Thread
{
public:
    explicit FirDesigner (QmixProcessor& p) : Thread ("Qmix FIR designer"), proc (p) {}
    ~FirDesigner() override { stopThread (2000); }
    void invalidate() { lastSig = -1.0; }

    void run() override
    {
        while (! threadShouldExit())
        {
            if (proc.phaseMode.load() == qmix::linearPhase && proc.prepared.load())
            {
                const double sig = signature();
                if (sig != lastSig) { lastSig = sig; build(); }
            }
            wait (15);
        }
    }

private:
    QmixProcessor& proc;
    std::atomic<double> lastSig { -1.0 };

    double signature() const
    {
        double h = proc.currentRate.load() * 1.0e-3 + proc.lpQuality.load() * 7.0 + proc.scaleParam->load() * 0.013;
        for (int b = 0; b < qmix::kNumBands; ++b)
        {
            const auto v = proc.bandValues (b);
            if (! v.used || ! v.on || qmix::dynActive (v.dyn, v.type, v.range)) continue;
            h += (b + 1) * (v.type * 1.7 + v.freq * 0.0137 + v.gain * 0.311 + v.q * 5.13 + v.slope * 0.77 + v.place * 2.9) * 1.0001;
            h += std::sin (v.freq + v.gain * 3.0 + v.q * 11.0 + b);
        }
        return h;
    }

    void build()
    {
        const double fs = proc.currentRate.load();
        const int N = firLength (proc.lpQuality.load());
        const double scale = proc.scaleParam->load() * 0.01;
        // modules analogiques par bin : Hl, Hr (stéréo + gauche / droite), Hm, Hs (Mid / Side)
        std::vector<double> Hl ((size_t) N / 2 + 1, 1.0), Hr = Hl, Hm = Hl, Hs = Hl;
        bool ms = false;
        const bool stereoIo = proc.getTotalNumOutputChannels() > 1;
        for (int b = 0; b < qmix::kNumBands; ++b)
        {
            const auto v = proc.bandValues (b);
            if (! v.used || ! v.on || qmix::dynActive (v.dyn, v.type, v.range)) continue;   // les bandes dynamiques restent en IIR « Analog »
            const auto d = qmix::designAnalog (v.type, v.freq, v.gain * scale, v.q, v.slope);
            const int place = stereoIo ? v.place : qmix::stereo;
            if (place == qmix::mid || place == qmix::side) ms = true;
            for (int k = 0; k <= N / 2; ++k)
            {
                const double f = jmax (1.0e-3, (double) k * fs / N);
                const double m = std::sqrt (qmix::analogMag2 (d, f));
                switch (place)
                {
                    case qmix::left:  Hl[(size_t) k] *= m; break;
                    case qmix::right: Hr[(size_t) k] *= m; break;
                    case qmix::mid:   Hm[(size_t) k] *= m; break;
                    case qmix::side:  Hs[(size_t) k] *= m; break;
                    default:          Hl[(size_t) k] *= m; Hr[(size_t) k] *= m; break;
                }
            }
            if (threadShouldExit()) return;
        }
        // matrice : LL = ½(Hm+Hs)Hl, LR = ½(Hm−Hs)Hr, RL = ½(Hm−Hs)Hl, RR = ½(Hm+Hs)Hr
        auto make = [&] (auto fn)
        {
            const int order = (int) std::round (std::log2 ((double) N));
            dsp::FFT fft (order);
            std::vector<float> buf ((size_t) N * 2, 0.0f);
            for (int k = 0; k <= N / 2; ++k)
            {
                const double m = fn (k);
                // phase linéaire : retard de N/2 échantillons -> (-1)^k
                buf[(size_t) (2 * k)] = (float) (m * ((k & 1) ? -1.0 : 1.0));
                buf[(size_t) (2 * k + 1)] = 0.0f;
            }
            fft.performRealOnlyInverseTransform (buf.data());
            AudioBuffer<float> ir (1, N);
            for (int n = 0; n < N; ++n)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * qmix::kPi * n / N);            // fenêtre de Hann centrée sur N/2
                ir.setSample (0, n, (float) (buf[(size_t) n] * w));
            }
            return ir;
        };
        if (! ms)
        {
            proc.conv[0]->loadImpulseResponse (make ([&] (int k) { return Hl[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            proc.conv[3]->loadImpulseResponse (make ([&] (int k) { return Hr[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            if (proc.crossNeeded.load())
            {
                proc.conv[1]->loadImpulseResponse (make ([] (int) { return 0.0; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
                proc.conv[2]->loadImpulseResponse (make ([] (int) { return 0.0; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
                crossOffAt = Time::getMillisecondCounter() + 400;       // fondu des termes croisés avant de les couper
            }
            else crossOffAt = 0;
        }
        else
        {
            proc.conv[0]->loadImpulseResponse (make ([&] (int k) { return 0.5 * (Hm[(size_t) k] + Hs[(size_t) k]) * Hl[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            proc.conv[1]->loadImpulseResponse (make ([&] (int k) { return 0.5 * (Hm[(size_t) k] - Hs[(size_t) k]) * Hr[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            proc.conv[2]->loadImpulseResponse (make ([&] (int k) { return 0.5 * (Hm[(size_t) k] - Hs[(size_t) k]) * Hl[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            proc.conv[3]->loadImpulseResponse (make ([&] (int k) { return 0.5 * (Hm[(size_t) k] + Hs[(size_t) k]) * Hr[(size_t) k]; }), fs, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            proc.crossNeeded = true;
            crossOffAt = 0;
        }
        proc.firReady = true;
    }
public:
    uint32 crossOffAt = 0;
};

//==============================================================================
QmixProcessor::QmixProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "QMIX", createLayout())
{
    for (auto& c : conv) c = std::make_unique<dsp::Convolution> (dsp::Convolution::NonUniform { 512 });
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        auto& p = bandParam[b];
        p.used   = apvts.getRawParameterValue (bandId (b, "used"));
        p.on     = apvts.getRawParameterValue (bandId (b, "on"));
        p.type   = apvts.getRawParameterValue (bandId (b, "type"));
        p.freq   = apvts.getRawParameterValue (bandId (b, "freq"));
        p.gain   = apvts.getRawParameterValue (bandId (b, "gain"));
        p.q      = apvts.getRawParameterValue (bandId (b, "q"));
        p.slope  = apvts.getRawParameterValue (bandId (b, "slope"));
        p.place  = apvts.getRawParameterValue (bandId (b, "place"));
        p.dyn    = apvts.getRawParameterValue (bandId (b, "dyn"));
        p.thresh = apvts.getRawParameterValue (bandId (b, "thresh"));
        p.range  = apvts.getRawParameterValue (bandId (b, "range"));
        p.dynauto = apvts.getRawParameterValue (bandId (b, "dynauto"));
        p.attack  = apvts.getRawParameterValue (bandId (b, "attack"));
        p.release = apvts.getRawParameterValue (bandId (b, "release"));
        dynDb[b] = 0.0f;
    }
    outParam   = apvts.getRawParameterValue ("output");
    powerParam = apvts.getRawParameterValue ("power");
    scaleParam = apvts.getRawParameterValue ("scale");
    colorParam = apvts.getRawParameterValue ("color");

    for (int i = 0; i < 128; ++i) { ccMap[i] = -1; ccMin[i] = 127; ccMax[i] = 0; }
    for (int i = 0; i < kMaxParams; ++i) { pendingValue[i] = 0.0f; pendingSet[i] = false; }
    jassert (getParameters().size() <= kMaxParams);
    designer = std::make_unique<FirDesigner> (*this);
    designer->startThread (Thread::Priority::low);
    startTimerHz (60);
}

QmixProcessor::~QmixProcessor() { stopTimer(); designer.reset(); }

bool QmixProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

double QmixProcessor::getTailLengthSeconds() const
{
    return phaseMode.load() == qmix::linearPhase ? (double) firLength (lpQuality.load()) / jmax (1.0, sr) : 0.0;
}

void QmixProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    prepared = false;
    sr = sampleRate;
    maxBlock = jmax (64, samplesPerBlock);
    currentRate = sampleRate;
    dryBuf.setSize (2, maxBlock * 2);
    lpIn.setSize (2, maxBlock * 2);
    lpTmp.setSize (4, maxBlock * 2);
    dryDelay.setSize (2, firLength (2) + maxBlock * 2 + 8);
    dryDelay.clear(); dryPos = 0;
    monoTmp.assign ((size_t) maxBlock * 2, 0.0f);
    workL.assign ((size_t) maxBlock * 2, 0.0);
    workR.assign ((size_t) maxBlock * 2, 0.0);
    for (auto& d : dsp) { d.reset(); d.primed = false; d.amt = 0.0; d.lastType = -1; d.env = 0.0; d.dynGain = 0.0; d.dynS1 = d.dynS2 = 0.0; }
    outSmooth = Decibels::decibelsToGain ((double) outParam->load());
    colour.prepare (sampleRate);
    colour.setMixTime (0.02);
    colorSmooth = colorParam->load() * 0.01;
    powerSmooth = powerParam->load() > 0.5f ? 1.0 : 0.0;
    for (auto& c : conv)
    {
        c->prepare ({ sampleRate, (uint32) (maxBlock * 2), 1 });
        c->reset();
    }
    crossNeeded = false; firReady = false;
    if (designer != nullptr) designer->invalidate();
    activeMode = -1;
    activeLatency = latencyFor (phaseMode.load(), lpQuality.load());
    setLatencySamples (activeLatency);
    prepared = true;
}

//==============================================================================
QmixProcessor::BandValues QmixProcessor::bandValues (int b) const
{
    const auto& p = bandParam[b];
    BandValues v;
    v.used = p.used->load() > 0.5f; v.on = p.on->load() > 0.5f; v.dyn = p.dyn->load() > 0.5f;
    v.type = (int) p.type->load(); v.slopePos = p.slope->load(); v.slope = (float) qmix::slopeDbFromPos (v.slopePos); v.place = (int) p.place->load();
    v.freq = p.freq->load(); v.gain = p.gain->load(); v.q = p.q->load();
    v.threshPos = p.thresh->load(); v.thresh = (float) qmix::threshDbFromPos (v.threshPos); v.range = p.range->load();
    v.threshAuto = qmix::threshIsAuto (v.threshPos) || p.dynauto->load() < 0.5f;
    v.attack = p.attack->load(); v.release = p.release->load();
    return v;
}

void QmixProcessor::setBandParam (int band, const char* what, float realValue)
{
    if (auto* p = apvts.getParameter (bandId (band, what)))
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
    presetDirty = true;
}

int QmixProcessor::createBand (float freq, float gain, int type)
{
    static const char* ids[] = { "type", "freq", "gain", "q", "slope", "place", "on", "dyn", "thresh", "range", "dynauto", "attack", "release" };
    for (int b = 0; b < qmix::kNumBands; ++b)
        if (bandParam[b].used->load() < 0.5f)
        {
            for (auto* id : ids) if (auto* p = apvts.getParameter (bandId (b, id))) p->beginChangeGesture();
            setBandParam (b, "type", (float) type);
            setBandParam (b, "freq", freq);
            setBandParam (b, "gain", qmix::hasGain (type) ? gain : 0.0f);
            setBandParam (b, "q", 1.0f);                       // Q = 1 : cloche d'une octave, coupe Butterworth
            setBandParam (b, "slope", 0.2f);                   // 12 dB/oct
            setBandParam (b, "place", 0.0f);
            setBandParam (b, "on", 1.0f);
            setBandParam (b, "dyn", 1.0f);                     // dynamique prête, sans effet tant que RANGE = 0
            setBandParam (b, "thresh", 0.6666667f);            // -20 dB
            setBandParam (b, "range", 0.0f);
            setBandParam (b, "dynauto", 1.0f);
            setBandParam (b, "attack", 0.5f);
            setBandParam (b, "release", 0.5f);
            setBandParam (b, "used", 1.0f);
            for (auto* id : ids) if (auto* p = apvts.getParameter (bandId (b, id))) p->endChangeGesture();
            return b;
        }
    return -1;
}

void QmixProcessor::deleteBand (int band)
{
    if (band < 0 || band >= qmix::kNumBands) return;
    setBandParam (band, "used", 0.0f);
}

//==============================================================================
void QmixProcessor::Fifo::push (const float* x, int n)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    if (n1 > 0) std::copy (x, x + n1, data.begin() + s1);
    if (n2 > 0) std::copy (x + n1, x + n1 + n2, data.begin() + s2);
    fifo.finishedWrite (n1 + n2);
}

int QmixProcessor::Fifo::pull (float* dst, int n)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (jmin (n, fifo.getNumReady()), s1, n1, s2, n2);
    if (n1 > 0) std::copy (data.begin() + s1, data.begin() + s1 + n1, dst);
    if (n2 > 0) std::copy (data.begin() + s2, data.begin() + s2 + n2, dst + n1);
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

//==============================================================================
//  Bandes IIR (Zero Latency / Analog) ; en phase linéaire, seulement les bandes dynamiques
//  Tout le trajet est en double précision. Chaque bande est traitée par blocs de 64 échantillons,
//  section par section (boucles serrées), et ses coefficients sont interpolés échantillon par
//  échantillon quand un réglage bouge : aucun bruit de zipper, même en automation rapide.
//==============================================================================
// rampe entre deux jeux de coefficients : on interpole g et k (fréquence et amortissement du filtre à
// variables d'état), jamais directement a1 / a2 / a3, pour que chaque échantillon soit un vrai filtre stable
static inline qmix::SectionCoeffs lerpCoeffs (const qmix::SectionCoeffs& a, const qmix::SectionCoeffs& b, double t) noexcept
{
    qmix::SectionCoeffs c = b;
    const double g = a.g + t * (b.g - a.g), k = a.k + t * (b.k - a.k);
    c.a1 = 1.0 / (1.0 + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    c.m0 = a.m0 + t * (b.m0 - a.m0); c.m1 = a.m1 + t * (b.m1 - a.m1); c.m2 = a.m2 + t * (b.m2 - a.m2);
    return c;
}

// une section sur un bloc, coefficients fixes ou interpolés (rampe linéaire de c0 vers c1)
static inline void runSection (double* y, int len, const qmix::SectionCoeffs& c0, const qmix::SectionCoeffs& c1, bool ramp, qmix::SvfState& st) noexcept
{
    double ic1 = st.ic1, ic2 = st.ic2;
    const double inv = 1.0 / len;
    if (c1.firstOrder)
    {
        for (int i = 0; i < len; ++i)
        {
            const double t = (i + 1) * inv;
            const double gg = ramp ? c0.g + t * (c1.g - c0.g) : c1.g;
            const double G = gg / (1.0 + gg);
            const double m0 = ramp ? c0.m0 + t * (c1.m0 - c0.m0) : c1.m0;
            const double m2 = ramp ? c0.m2 + t * (c1.m2 - c0.m2) : c1.m2;
            const double x = y[i];
            const double v = (x - ic1) * G;
            const double lp = v + ic1;
            ic1 = lp + v;
            y[i] = m0 * x + m2 * lp;
        }
    }
    else if (! ramp)
    {
        const double a1 = c1.a1, a2 = c1.a2, a3 = c1.a3, m0 = c1.m0, m1 = c1.m1, m2 = c1.m2;
        for (int i = 0; i < len; ++i)
        {
            const double x = y[i];
            const double v3 = x - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            y[i] = m0 * x + m1 * v1 + m2 * v2;
        }
    }
    else
    {
        for (int i = 0; i < len; ++i)
        {
            const auto c = lerpCoeffs (c0, c1, (i + 1) * inv);
            const double x = y[i];
            const double v3 = x - ic2;
            const double v1 = c.a1 * ic1 + c.a2 * v3;
            const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            y[i] = c.m0 * x + c.m1 * v1 + c.m2 * v2;
        }
    }
    st.ic1 = ic1; st.ic2 = ic2;
}

void QmixProcessor::runBands (double* L, double* R, int n, bool dynamicOnly, int mode)
{
    const double scale = scaleParam->load() * 0.01;
    constexpr int kSub = 64;
    const double aSm  = 1.0 - std::exp (-(double) kSub / (0.025 * sr));   // ~25 ms
    const double aAmt = 1.0 - std::exp (-(double) kSub / (0.012 * sr));   // ~12 ms
    const double atk  = 1.0 - std::exp (-1.0 / (0.004 * sr));             // détecteur : 4 ms
    const double rel  = 1.0 - std::exp (-1.0 / (0.120 * sr));             //             120 ms
    const int designMode = mode == qmix::zeroLatency ? qmix::zeroLatency : qmix::analog;
    // en phase linéaire, les bandes dynamiques restent en Analog « Clean »
    const int flavour = (designMode == qmix::analog && ! dynamicOnly) ? analogFlavour.load() : (int) qmix::flavourClean;
    const int modeKey = designMode * 10 + flavour;        // un changement de caractère = fondu court, comme un changement de forme
    const int selectEvery = jmax (1, (int) (0.02 * sr / kSub));            // Analog : nouveau choix des sections au plus toutes les 20 ms

    double x0[kSub], x1[kSub], y0[kSub], y1[kSub];

    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        auto& p = bandParam[b];
        auto& d = dsp[b];
        const int type  = (int) p.type->load();
        const bool isDyn = qmix::dynActive (p.dyn->load() > 0.5f, type, p.range->load());
        const bool active = p.used->load() > 0.5f && p.on->load() > 0.5f && (! dynamicOnly || isDyn);
        const double slopeDb = qmix::slopeDbFromPos (p.slope->load());
        const int slope = qmix::slopeKey (type, slopeDb);
        const int place = R != nullptr ? (int) p.place->load() : 0;
        const double tf = (double) p.freq->load(), tg = (double) p.gain->load() * scale, tq = (double) p.q->load();
        const double thrPos = (double) p.thresh->load(), rng = (double) p.range->load() * scale;
        const bool autoThr = qmix::threshIsAuto (thrPos) || p.dynauto->load() < 0.5f;
        // détecteur : puissance dans la bande, lissée sur 1 ms ; l'action suit en 0,4 ms (attaque) et revient en deux étages
        // de 250 et 53 ms (retour) à 50 % ; de 0 à 100 % : quatre fois plus rapide à quatre fois plus lent
        const double detB = 1.0 - std::exp (-1.0 / (0.001 * sr));
        const double kA = std::pow (4.0, (p.attack->load() - 0.5) * 2.0), kR = std::pow (4.0, (p.release->load() - 0.5) * 2.0);
        const double tAtk = 0.0004 * kA, tRel1 = 0.250 * kR, tRel2 = 0.053 * kR;

        if (! active && d.amt < 1.0e-5)
        {
            if (d.primed) { d.reset(); d.primed = false; }
            d.amt = 0.0; d.lastType = -1; d.env = 0.0; d.dynGain = 0.0; d.dynS1 = d.dynS2 = 0.0; dynDb[b] = 0.0f;
            continue;
        }
        if (! d.primed) { d.sFreq = tf; d.sGain = tg; d.sQ = tq; d.primed = true; d.reset(); d.lastType = type; d.lastSlope = slope; d.lastMode = modeKey; d.dFreq = -1; d.kFreq = -1; d.n = 0; }

        const bool shapeChange = type != d.lastType || slope != d.lastSlope || modeKey != d.lastMode;
        const double targetAmt = (active && ! shapeChange) ? 1.0 : 0.0;
        bool pending = shapeChange;                                // tant que le fondu n'est pas fini, l'ancienne structure (forme et pente) reste en place

        // détecteur : passe-bande à la fréquence de la bande (plateaux : Q large)
        if (isDyn)
        {
            qmix::Section ds; ds.fn = tf; ds.k = 1.0 / (type != qmix::bell ? 0.7 : jlimit (0.3, 8.0, tq)); ds.m0 = 0; ds.m1 = ds.k; ds.m2 = 0;
            ds.g = qmix::prewarp (tf, sr);
            d.det.from (ds);
        }

        for (int start = 0; start < n; start += kSub)
        {
            const int len = jmin (kSub, n - start);
            const double amtPrev = d.amt;
            d.amt += (targetAmt - d.amt) * aAmt;
            bool justReset = false;
            if (shapeChange && d.amt < 1.0e-3) { d.lastType = type; d.lastSlope = slope; d.lastMode = modeKey; d.reset(); d.amt = 0.0; d.dFreq = -1; d.kFreq = -1; justReset = true; pending = false; }
            d.sFreq *= std::pow (tf / d.sFreq, aSm);
            d.sQ    *= std::pow (tq / d.sQ, aSm);
            d.sGain += (tg - d.sGain) * aSm;
            if (std::abs (d.sFreq / tf - 1.0) < 1.0e-5) d.sFreq = tf;             // arrivée exacte : plus aucun recalcul
            if (std::abs (d.sQ / tq - 1.0) < 1.0e-5) d.sQ = tq;
            if (std::abs (d.sGain - tg) < 1.0e-4) d.sGain = tg;
            const double slopeNow = pending && d.dFreq >= 0 ? d.dSlope : slopeDb;
            const bool slopeMoved = std::abs (slopeNow - d.dSlope) > 1.0e-4;

            // bande dynamique : niveau dans la bande -> gain ajouté (1 dB par dB au-dessus du seuil, genou doux de 27 dB, jusqu'à RANGE)
            double dyn = 0.0;
            if (isDyn)
            {
                double env = d.env;
                for (int i = start; i < start + len; ++i)
                {
                    double x;
                    switch (place)
                    {
                        case qmix::left:  x = std::abs (d.det.tick (L[i], d.detSt[0])); break;
                        case qmix::right: x = std::abs (d.det.tick (R[i], d.detSt[1])); break;
                        case qmix::mid:   x = std::abs (d.det.tick (0.5 * (L[i] + R[i]), d.detSt[0])); break;
                        case qmix::side:  x = std::abs (d.det.tick (0.5 * (L[i] - R[i]), d.detSt[1])); break;
                        default:          x = std::abs (d.det.tick (L[i], d.detSt[0]));
                                          if (R != nullptr) x = jmax (x, std::abs (d.det.tick (R[i], d.detSt[1])));
                                          break;
                    }
                    env += (x * x - env) * detB;
                }
                d.env = env;
                const double envDb = 10.0 * std::log10 (2.0 * env + 1.0e-18) - 0.72;   // crête équivalente d'un sinus (ondulation du détecteur compensée)
                // seuil automatique : -20,5 dB dans la bande
                const double thr = autoThr ? -20.5 : qmix::threshDbFromPos (thrPos);
                const double over = envDb - thr;
                constexpr double knee = 27.0;
                const double o = over <= -knee * 0.5 ? 0.0 : over >= knee * 0.5 ? over : (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
                const double want = jmin (std::abs (rng), o), T = (double) len / sr;
                if (want > d.dynS1) d.dynS1 += (want - d.dynS1) * (1.0 - std::exp (-T / tAtk)); else d.dynS1 += (want - d.dynS1) * (1.0 - std::exp (-T / tRel1));
                if (d.dynS1 > d.dynS2) d.dynS2 += (d.dynS1 - d.dynS2) * (1.0 - std::exp (-T / tAtk)); else d.dynS2 += (d.dynS1 - d.dynS2) * (1.0 - std::exp (-T / tRel2));
                dyn = (rng >= 0 ? 1.0 : -1.0) * d.dynS2;
                d.dynGain = dyn;
                dynDb[b] = (float) dyn;
            }
            else if (d.dynGain != 0.0) { d.dynGain = 0.0; dynDb[b] = 0.0f; }

            //---------------------------------------------------------- coefficients (seulement si un réglage a bougé)
            const bool gainType = qmix::hasGain (d.lastType);
            const double gNow = gainType ? (d.sGain + dyn) * d.amt : d.sGain;
            bool ramp = false;
            ++d.sinceSelect;
            if (d.dFreq < 0 || d.sFreq != d.dFreq || std::abs (gNow - d.dGain) > 0.002 || d.sQ != d.dQ || slopeMoved)
            {
                // Analog : le choix de la meilleure façon d'apparier chaque section (coûteux) n'est refait que si la
                // bande a nettement bougé, et au plus toutes les 20 ms ; entre deux, la même façon est réutilisée.
                const bool moved = d.kFreq < 0 || std::abs (std::log (d.sFreq / d.kFreq)) > 0.12 || std::abs (gNow - d.kGain) > 1.5
                                   || std::abs (std::log (d.sQ / d.kQ)) > 0.15;
                const bool reselect = d.kFreq < 0 || (moved && d.sinceSelect >= selectEvery);
                if (reselect) { d.kFreq = d.sFreq; d.kGain = gNow; d.kQ = d.sQ; d.sinceSelect = 0; }
                const auto des = qmix::design (d.lastType, d.sFreq, gNow, d.sQ, slopeNow, sr, designMode, d.kinds, ! reselect, flavour);
                ramp = ! justReset && d.n == des.n && d.dFreq >= 0;
                for (int s = 0; s < des.n; ++s) { d.cPrev[s] = d.c[s]; d.c[s].from (des.s[s]); }
                d.n = des.n;
                d.dFreq = d.sFreq; d.dGain = gNow; d.dQ = d.sQ; d.dSlope = slopeNow;
            }
            const double wet0 = gainType ? 1.0 : (justReset ? 0.0 : amtPrev), wet1 = gainType ? 1.0 : d.amt;

            //---------------------------------------------------------- filtrage
            auto runChannel = [&] (const double* xin, double* yout, int ch)
            {
                std::copy (xin, xin + len, yout);
                for (int s = 0; s < d.n; ++s) runSection (yout, len, ramp ? d.cPrev[s] : d.c[s], d.c[s], ramp, d.st[ch][s]);
                if (wet0 != 1.0 || wet1 != 1.0)
                    for (int i = 0; i < len; ++i)
                    {
                        const double w = wet0 + (wet1 - wet0) * (i + 1) / len;
                        yout[i] = xin[i] + w * (yout[i] - xin[i]);
                    }
            };
            double* l = L + start;
            double* r = R != nullptr ? R + start : nullptr;
            switch (place)
            {
                case qmix::left:  runChannel (l, y0, 0); std::copy (y0, y0 + len, l); break;
                case qmix::right: runChannel (r, y1, 1); std::copy (y1, y1 + len, r); break;
                case qmix::mid:
                case qmix::side:
                {
                    for (int i = 0; i < len; ++i) { x0[i] = 0.5 * (l[i] + r[i]); x1[i] = 0.5 * (l[i] - r[i]); }
                    if (place == qmix::mid) { runChannel (x0, y0, 0); std::copy (y0, y0 + len, x0); }
                    else                    { runChannel (x1, y1, 1); std::copy (y1, y1 + len, x1); }
                    for (int i = 0; i < len; ++i) { l[i] = x0[i] + x1[i]; r[i] = x0[i] - x1[i]; }
                    break;
                }
                default:
                    runChannel (l, y0, 0); std::copy (y0, y0 + len, l);
                    if (r != nullptr) { runChannel (r, y1, 1); std::copy (y1, y1 + len, r); }
                    break;
            }
        }
    }
}

//==============================================================================
void QmixProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int numCh = jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (n == 0 || numCh == 0) return;
    if (n > maxBlock * 2)                                       // bloc plus grand qu'annoncé : découpé, jamais d'allocation
    {
        for (int s0 = 0; s0 < n; s0 += maxBlock)
        {
            AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), s0, jmin (maxBlock, n - s0));
            processBlock (part, midi);
        }
        return;
    }

    //-------------------------------------------------------------- MIDI : Learn + CC appris (file vers le thread de messages)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        const int lp = learnParam.load();
        if (lp >= 0)
        {
            for (auto& x : ccMap) if (x.load() == lp) x = -1;
            ccMap[cc] = lp; learnParam = -1; lastLearnedCc = cc;
            ccMin[cc] = v; ccMax[cc] = v;
        }
        const int pi = ccMap[cc].load();
        if (pi < 0 || pi >= kMaxParams) continue;
        if (v < ccMin[cc].load()) ccMin[cc] = v;
        if (v > ccMax[cc].load()) ccMax[cc] = v;
        const int lo = ccMin[cc].load(), hi = ccMax[cc].load();
        float x = (float) v / 127.0f;
        if (hi - lo >= 64) x = jlimit (0.0f, 1.0f, ((float) (v - lo) - 1.0f) / jmax (1.0f, (float) (hi - lo) - 2.0f));
        pendingValue[pi] = x;
        pendingSet[pi] = true;
        midiActivity.fetch_add (1);
    }
    midi.clear();

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    double* wL = workL.data();
    double* wR = numCh > 1 ? workR.data() : nullptr;

    //-------------------------------------------------------------- analyseur : entrée
    const int am = analyzerMode.load();
    if (am == 2)
    {
        for (int i = 0; i < n; ++i) monoTmp[(size_t) i] = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
        preFifo.push (monoTmp.data(), n);
    }

    const int mode = phaseMode.load();
    const int quality = lpQuality.load();
    if (mode != activeMode || (mode == qmix::linearPhase && quality != activeQuality))
    {
        if (activeMode >= 0) fadeIn = (int) (0.04 * sr);       // changement de mode : court fondu d'entrée
        if (mode == qmix::linearPhase) { firReady = false; if (designer != nullptr) designer->invalidate(); }
        activeMode = mode; activeQuality = quality;
        for (auto& d : dsp) { d.reset(); d.dFreq = -1; }
    }
    // phase linéaire : silence tant que les nouveaux filtres ne sont pas chargés (sinon un court passage non retardé).
    // En rendu hors temps réel (bounce), on attend plutôt les filtres : le fichier rendu ne commence jamais par un blanc.
    if (mode == qmix::linearPhase && ! firReady.load() && isNonRealtime())
    {
        for (int k = 0; k < 400 && ! firReady.load(); ++k) Thread::sleep (5);
        Thread::sleep (60);                                    // chargement du filtre par le moteur de convolution
        fadeIn = 0;
    }
    if (mode == qmix::linearPhase && ! firReady.load()) fadeIn = jmax (fadeIn, (int) (0.04 * sr));
    const int latency = latencyFor (mode, lpQuality.load());

    // chemin sec (Power), retardé de la latence en phase linéaire
    for (int c = 0; c < numCh; ++c) dryBuf.copyFrom (c, 0, buffer, c, 0, n);
    {
        const int len = dryDelay.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const int rd = (dryPos - latency + len) % len;
            for (int c = 0; c < numCh; ++c)
            {
                dryDelay.setSample (c, dryPos, dryBuf.getSample (c, i));
                dryBuf.setSample (c, i, dryDelay.getSample (c, rd));
            }
            dryPos = (dryPos + 1) % len;
        }
    }

    //-------------------------------------------------------------- égalisation
    if (mode == qmix::linearPhase)
    {
        const bool cross = R != nullptr && crossNeeded.load();
        for (int c = 0; c < numCh; ++c) lpIn.copyFrom (c, 0, buffer, c, 0, n);
        auto runConv = [&] (int idx, int srcCh, int tmpCh)
        {
            lpTmp.copyFrom (tmpCh, 0, lpIn, srcCh, 0, n);
            float* ch[1] = { lpTmp.getWritePointer (tmpCh) };
            dsp::AudioBlock<float> blk (ch, 1, (size_t) n);
            conv[idx]->process (dsp::ProcessContextReplacing<float> (blk));
        };
        runConv (0, 0, 0);
        if (R != nullptr) runConv (3, 1, 3);
        if (cross) { runConv (1, 1, 1); runConv (2, 0, 2); }
        for (int i = 0; i < n; ++i)
        {
            wL[i] = (double) lpTmp.getSample (0, i) + (cross ? (double) lpTmp.getSample (1, i) : 0.0);
            if (wR != nullptr) wR[i] = (double) lpTmp.getSample (3, i) + (cross ? (double) lpTmp.getSample (2, i) : 0.0);
        }
        runBands (wL, wR, n, true, qmix::analog);              // bandes dynamiques : IIR « Analog » après le RIF
    }
    else
    {
        for (int i = 0; i < n; ++i) { wL[i] = L[i]; if (wR != nullptr) wR[i] = R[i]; }
        runBands (wL, wR, n, false, mode);
    }

    //-------------------------------------------------------------- couleur de console (Analog CRISP / Vintage), après l'égalisation
    {
        const int fl = analogFlavour.load();
        const bool on = mode == qmix::analog && fl != qmix::flavourClean && colorParam->load() > 0.05f;
        colorSmooth += (colorParam->load() * 0.01 - colorSmooth) * jmin (1.0, (double) n / (0.03 * sr));
        if (on) colour.setup (fl == qmix::flavourCrisp ? qmix::ConsoleColour::crisp : qmix::ConsoleColour::vintage, colorSmooth);
        if (on || colour.mixLevel() > 1.0e-6)
            for (int i = 0; i < n; ++i)
            {
                wL[i] = colour.process (wL[i], 0, on ? 1.0 : 0.0);
                if (wR != nullptr) wR[i] = colour.process (wR[i], 1, on ? 1.0 : 0.0);
            }
    }

    //-------------------------------------------------------------- sortie + Power (fondu, sans clic)
    const double outT = Decibels::decibelsToGain ((double) outParam->load());
    const double pT = powerParam->load() > 0.5f ? 1.0 : 0.0;
    const double aO = 1.0 - std::exp (-1.0 / (0.02 * sr));
    const int fadeLen = jmax (1, (int) (0.04 * sr));
    for (int i = 0; i < n; ++i)
    {
        outSmooth += (outT - outSmooth) * aO;
        powerSmooth += (pT - powerSmooth) * aO;
        double fade = 1.0;
        if (fadeIn > 0) { fade = 1.0 - (double) fadeIn / fadeLen; --fadeIn; }
        for (int c = 0; c < numCh; ++c)
        {
            const double wet = c == 0 ? wL[i] : wR[i];
            const double dryv = (double) dryBuf.getSample (c, i);
            buffer.getWritePointer (c)[i] = (float) (fade * (dryv + powerSmooth * (wet * outSmooth - dryv)));
        }
    }

    //-------------------------------------------------------------- analyseur : sortie
    if (am > 0)
    {
        for (int i = 0; i < n; ++i) monoTmp[(size_t) i] = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
        postFifo.push (monoTmp.data(), n);
    }
}

//==============================================================================
//  Contournement par l'hôte : le son passe tel quel, mais retardé de la latence annoncée
//  (sinon, en Linear Phase, la piste contournée serait en avance sur le reste du mixage).
void QmixProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numCh = jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    const int latency = getLatencySamples();
    const int len = dryDelay.getNumSamples();
    if (len <= latency + 1) return;
    for (int i = 0; i < n; ++i)
    {
        const int rd = (dryPos - latency + len) % len;
        for (int c = 0; c < numCh; ++c)
        {
            dryDelay.setSample (c, dryPos, buffer.getSample (c, i));
            buffer.setSample (c, i, dryDelay.getSample (c, rd));
        }
        dryPos = (dryPos + 1) % len;
    }
    for (auto& d : dsp) { d.reset(); d.primed = false; d.amt = 0.0; }   // reprise propre à la sortie du contournement
}

//==============================================================================
void QmixProcessor::timerCallback()
{
    auto& params = getParameters();
    for (int i = 0; i < params.size() && i < kMaxParams; ++i)
        if (pendingSet[i].exchange (false))
        {
            auto* p = params[i];
            p->beginChangeGesture();
            p->setValueNotifyingHost (pendingValue[i].load());
            p->endChangeGesture();
        }
    // latence annoncée à l'hôte (thread de messages)
    const int lat = latencyFor (phaseMode.load(), lpQuality.load());
    if (lat != getLatencySamples()) setLatencySamples (lat);
    // termes croisés coupés après leur fondu vers zéro
    if (designer != nullptr && designer->crossOffAt != 0 && Time::getMillisecondCounter() > designer->crossOffAt)
    {
        designer->crossOffAt = 0;
        crossNeeded = false;
    }
}

int QmixProcessor::paramIndexOf (const String& id) const
{
    auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (params[i]))
            if (wp->paramID == id) return i;
    return -1;
}

int QmixProcessor::ccForParam (int pi) const
{
    for (int c = 0; c < 128; ++c) if (ccMap[c].load() == pi) return c;
    return -1;
}

void QmixProcessor::clearMidiFor (int pi)
{
    for (auto& x : ccMap) if (x.load() == pi) x = -1;
    if (learnParam.load() == pi) learnParam = -1;
}

// plateaux, tilt et passe-bande d'avant 1.4.0 (voir plus bas)
static void migrateShape (int type, float& q, float& slopePos)
{
    if (type == qmix::lowShelf || type == qmix::highShelf || type == qmix::tiltShelf)
        q = jlimit (0.025f, 40.0f, (float) std::pow ((double) q, 1.0 / qmix::kShelfQExp));
    if (type == qmix::lowShelf || type == qmix::highShelf || type == qmix::tiltShelf || type == qmix::bandPass) slopePos = 0.2f;
    if (type == qmix::lowCut || type == qmix::highCut) slopePos = jmax (0.1f, slopePos);
}

//==============================================================================
const std::vector<QmixProcessor::FactoryPreset>& QmixProcessor::factoryPresets()
{
    using namespace qmix;
    static const std::vector<FactoryPreset> p = {
        { "Flat", {} },
        { "Vocal Presence",   { { lowCut, 90, 0, 0.7071f, 3 }, { bell, 250, -2.5f, 1.2f }, { bell, 3200, 2.5f, 0.9f }, { highShelf, 11000, 2.0f, 0.7f } } },
        { "Vocal De-Ess",     { { lowCut, 80, 0, 0.7071f, 3 }, { bell, 6500, 0.0f, 3.0f, 3, 0, true, -30.0f, -8.0f }, { highShelf, 10000, 1.5f, 0.7f } } },
        { "Guitar Cab Tamer", { { lowCut, 80, 0, 0.7071f, 3 }, { bell, 420, -2.0f, 1.4f }, { bell, 3800, 0.0f, 2.2f, 3, 0, true, -28.0f, -5.0f }, { highCut, 9500, 0, 0.7071f, 1 } } },
        { "Tight Bass",       { { lowCut, 35, 0, 0.7071f, 3 }, { bell, 90, 2.0f, 1.0f }, { bell, 280, -3.0f, 1.3f }, { bell, 1800, 1.5f, 1.0f } } },
        { "Mud Cut",          { { bell, 300, -4.0f, 1.6f } } },
        { "Air",              { { highShelf, 12000, 3.0f, 0.7f } } },
        { "Telephone",        { { lowCut, 400, 0, 0.7071f, 3 }, { highCut, 3400, 0, 0.7071f, 3 }, { bell, 1500, 4.0f, 1.0f } } },
        { "Mid / Side Wide",  { { lowCut, 120, 0, 0.7071f, 1, side }, { highShelf, 8000, 2.5f, 0.7f, 3, side }, { bell, 3000, -1.0f, 1.0f, 3, mid } } },
        { "Warm Tilt",        { { tiltShelf, 900, -3.0f, 0.7071f } } },
    };
    return p;
}

int QmixProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const String QmixProcessor::getProgramName (int i) { return isPositiveAndBelow (i, (int) factoryPresets().size()) ? String (factoryPresets()[(size_t) i].name) : String(); }
void QmixProcessor::setCurrentProgram (int i) { if (isPositiveAndBelow (i, getNumPrograms())) loadFactoryPreset (i); }

void QmixProcessor::loadFactoryPreset (int index)
{
    const auto& fp = factoryPresets()[(size_t) jlimit (0, (int) factoryPresets().size() - 1, index)];
    for (int b = 0; b < qmix::kNumBands; ++b) setBandParam (b, "used", 0.0f);
    int b = 0;
    for (const auto& x : fp.bands)
    {
        // valeurs d'usine écrites dans l'ancienne convention de Q (avant 1.3.0) : converties pour garder le même son
        setBandParam (b, "type", (float) x.type); setBandParam (b, "freq", x.freq);
        setBandParam (b, "gain", x.type == qmix::tiltShelf ? x.gain * 0.5f : x.gain);
        float q = jmin (40.0f, x.q * 1.41421356f), slope = (float) qmix::slopePosFromDb (x.type == qmix::bell ? 12.0 : kOldSlopes[jlimit (0, 8, x.slope)]);
        migrateShape (x.type, q, slope);
        setBandParam (b, "q", q); setBandParam (b, "slope", slope);
        setBandParam (b, "place", (float) x.place);
        setBandParam (b, "dyn", 1.0f); setBandParam (b, "thresh", (float) qmix::threshPosFromDb (x.thresh)); setBandParam (b, "range", x.dyn ? x.range : 0.0f);
        setBandParam (b, "dynauto", 1.0f); setBandParam (b, "attack", 0.5f); setBandParam (b, "release", 0.5f);
        setBandParam (b, "on", 1.0f); setBandParam (b, "used", 1.0f);
        ++b;
    }
    if (auto* o = apvts.getParameter ("output")) o->setValueNotifyingHost (o->convertTo0to1 (fp.out));
    currentPreset = index;
    presetName = fp.name;
    presetDirty = false;
}

ValueTree QmixProcessor::savePresetTree() const
{
    ValueTree t ("QMIXPRESET");
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (wp->paramID != "power")
                t.setProperty (wp->paramID, p->getValue(), nullptr);
    t.setProperty ("mode", phaseMode.load(), nullptr);
    t.setProperty ("flavour", analogFlavour.load(), nullptr);
    t.setProperty ("qfmt", 4, nullptr);
    return t;
}

void QmixProcessor::loadPresetTree (const ValueTree& tIn, const String& name)
{
    auto t = tIn.createCopy();
    if ((int) t.getProperty ("qfmt", 1) < 4) migrateOldPreset (t, (int) t.getProperty ("qfmt", 1));
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (t.hasProperty (wp->paramID))
                p->setValueNotifyingHost ((float) t[wp->paramID]);
    if (t.hasProperty ("mode")) phaseMode = jlimit (0, qmix::numModes - 1, (int) t["mode"]);
    if (t.hasProperty ("flavour")) analogFlavour = jlimit (0, qmix::numFlavours - 1, (int) t["flavour"]);
    presetName = name;
    currentPreset = -1;
    presetDirty = false;
}

//==============================================================================
//  Projets et presets des versions précédentes, convertis à l'ouverture pour garder le même son :
//   - avant 1.3.0 (format 1) : Q affiché = Q classique, tilt à ±gain/2, 8 formes, pente des cloches sans effet ;
//   - avant 1.3.1 (format 2) : pente en 9 crans (index), seuil en dB de −60 à 0 ;
//   - avant 1.4.0 (format 3) : Q des plateaux plus nerveux, pente sans effet sur plateaux et passe-bande, coupes >= 6 dB/oct.
static void migrateBandValues (int fmt, int& type, float& q, float& gain, float& slopeIdx, float& thresh)
{
    if (fmt < 2)
    {
        q = jlimit (0.025f, 40.0f, q * 1.41421356f);
        if (type == qmix::tiltShelf) gain *= 0.5f;
        if (type == qmix::bell) slopeIdx = 1.0f;
    }
    if (fmt < 3)                                                    // index de pente -> position ; seuil en dB -> position
    {
        slopeIdx = (float) qmix::slopePosFromDb (kOldSlopes[jlimit (0, 8, (int) std::round (slopeIdx))]);
        thresh = (float) qmix::threshPosFromDb (thresh);
    }
    migrateShape (type, q, slopeIdx);
}

void QmixProcessor::migrateOldState (ValueTree& t, int fmt)
{
    auto find = [&t] (const String& pid) { for (auto c : t) if (c.hasType ("PARAM") && c["id"].toString() == pid) return c; return ValueTree(); };
    auto get = [&] (const String& pid, float def) { auto c = find (pid); return c.isValid() ? (float) c["value"] : def; };
    auto set = [&] (const String& pid, float v) { auto c = find (pid); if (c.isValid()) c.setProperty ("value", v, nullptr); };
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        int type = (int) std::round (get (bandId (b, "type"), 0.0f));
        float q = get (bandId (b, "q"), 1.0f), gain = get (bandId (b, "gain"), 0.0f);
        float slope = get (bandId (b, "slope"), 3.0f), thresh = get (bandId (b, "thresh"), -24.0f);
        migrateBandValues (fmt, type, q, gain, slope, thresh);
        set (bandId (b, "q"), q); set (bandId (b, "gain"), gain); set (bandId (b, "slope"), slope); set (bandId (b, "thresh"), thresh);
    }
}

void QmixProcessor::migrateOldPreset (ValueTree& t, int fmt)
{
    // presets utilisateur : valeurs normalisées (0..1)
    auto P = [this] (int b, const char* w) { return apvts.getParameter (bandId (b, w)); };
    for (int b = 0; b < qmix::kNumBands; ++b)
    {
        const auto tid = bandId (b, "type"), qid = bandId (b, "q"), gid = bandId (b, "gain"), sid = bandId (b, "slope"), hid = bandId (b, "thresh");
        if (! t.hasProperty (tid)) continue;
        int type = (int) std::round ((float) t[tid] * (fmt < 2 ? 7.0f : 9.0f));
        float q = P (b, "q")->convertFrom0to1 ((float) t.getProperty (qid, P (b, "q")->convertTo0to1 (1.0f)));
        float gain = P (b, "gain")->convertFrom0to1 ((float) t.getProperty (gid, 0.5f));
        float slope = fmt < 3 ? std::round ((float) t.getProperty (sid, 3.0f / 8.0f) * 8.0f) : (float) t.getProperty (sid, 0.2f);
        float thresh = fmt < 3 ? -60.0f + 60.0f * (float) t.getProperty (hid, 0.6f) : (float) t.getProperty (hid, 0.6666667f);
        migrateBandValues (fmt, type, q, gain, slope, thresh);
        t.setProperty (tid, P (b, "type")->convertTo0to1 ((float) type), nullptr);
        t.setProperty (qid, P (b, "q")->convertTo0to1 (q), nullptr);
        t.setProperty (gid, P (b, "gain")->convertTo0to1 (gain), nullptr);
        t.setProperty (sid, slope, nullptr);
        t.setProperty (hid, thresh, nullptr);
    }
}

//==============================================================================
void QmixProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiSize", uiSizeIdx.load(), nullptr);
    state.setProperty ("analyzer", analyzerMode.load(), nullptr);
    state.setProperty ("range", rangeIdx.load(), nullptr);
    state.setProperty ("glow", glowIdx.load(), nullptr);
    state.setProperty ("mode", phaseMode.load(), nullptr);
    state.setProperty ("lpQuality", lpQuality.load(), nullptr);
    state.setProperty ("flavour", analogFlavour.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetDirty", presetDirty.load(), nullptr);
    String map;
    for (int c = 0; c < 128; ++c)
        if (ccMap[c].load() >= 0)
            if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (getParameters()[ccMap[c].load()]))
                map << c << "=" << wp->paramID << ";";
    state.setProperty ("midiMap", map, nullptr);
    state.setProperty ("qfmt", 4, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void QmixProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto t = ValueTree::fromXml (*xml);
        if (! t.isValid()) return;
        if ((int) t.getProperty ("qfmt", 1) < 4) migrateOldState (t, (int) t.getProperty ("qfmt", 1));
        apvts.replaceState (t);
        uiSizeIdx    = (int) t.getProperty ("uiSize", -1);
        uiSizeIdx = -1;   // NINEHANDS_SIZE_SESSION : la fenetre rouvre a la taille par defaut du plugin (taille de l'instance gardee pendant la session seulement)
        analyzerMode = (int) t.getProperty ("analyzer", 1);
        rangeIdx     = (int) t.getProperty ("range", 1);
        glowIdx      = (int) t.getProperty ("glow", 2);
        phaseMode    = jlimit (0, qmix::numModes - 1, (int) t.getProperty ("mode", (int) qmix::analog));
        lpQuality    = jlimit (0, 2, (int) t.getProperty ("lpQuality", 1));
        analogFlavour = jlimit (0, qmix::numFlavours - 1, (int) t.getProperty ("flavour", 0));
        currentPreset = (int) t.getProperty ("preset", 0);
        presetName   = t.getProperty ("presetName", "Flat").toString();
        presetDirty  = (bool) t.getProperty ("presetDirty", false);
        for (auto& x : ccMap) x = -1;
        for (auto& e : StringArray::fromTokens (t.getProperty ("midiMap").toString(), ";", ""))
        {
            const int c = e.upToFirstOccurrenceOf ("=", false, false).getIntValue();
            const int pi = paramIndexOf (e.fromFirstOccurrenceOf ("=", false, false));
            if (isPositiveAndBelow (c, 128) && pi >= 0) ccMap[c] = pi;
        }
    }
}

AudioProcessorEditor* QmixProcessor::createEditor() { return new QmixEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QmixProcessor(); }
