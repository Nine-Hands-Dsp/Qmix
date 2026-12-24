#pragma once
#include <cmath>
#include <complex>
#include <algorithm>

//==============================================================================
//  QMix : calcul des filtres (partagé par le moteur audio et l'affichage)
//  Chaque bande est une cascade de sections décrites d'abord en analogique
//  (fréquence propre fn en Hz, fonction de transfert en s = j f / fn).
//  Trois façons de les passer en numérique :
//   - Zero Latency : transformée bilinéaire ; les cloches très
//     aiguës se resserrent près de Nyquist ;
//   - Analog : sections « appariées » (pôles analogiques transposés exactement,
//     zéros calculés pour retrouver le module analogique à 0 Hz, à fn et à
//     Nyquist) : plus de resserrement dans l'aigu, phase analogique, latence nulle ;
//   - Linear Phase : le module analogique exact sert de cible à un filtre RIF
//     symétrique (moteur dans PluginProcessor).
//  Toutes les sections numériques sont exécutées sous forme de filtres à
// variables d'état, très stables quand
//  tourne les réglages en temps réel. La courbe affichée utilise exactement la
//  même fonction de transfert que le moteur audio.
//==============================================================================
namespace qmix
{
    constexpr int kNumBands    = 24;
    constexpr int kMaxSections = 32;         // cloche à pente maximale : cloche + 2 paires de plateaux (ordres 13 et 14)
    constexpr double kPi = 3.14159265358979323846;

    enum BandType { bell = 0, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tiltShelf, flatTilt, allPass, numTypes };
    inline const char* typeName (int t)
    {
        static const char* n[numTypes] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt", "All Pass" };
        return n[std::clamp (t, 0, numTypes - 1)];
    }
    inline const char* typeShort (int t)
    {
        static const char* n[numTypes] = { "BELL", "LO SHELF", "HI SHELF", "LO CUT", "HI CUT", "NOTCH", "BAND PASS", "TILT", "FLAT TILT", "ALL PASS" };
        return n[std::clamp (t, 0, numTypes - 1)];
    }
    inline bool hasGain (int t)  { return t == bell || t == lowShelf || t == highShelf || t == tiltShelf || t == flatTilt; }
    inline bool hasSlope (int t) { return t != notch && t != flatTilt && t != allPass; }   // cloche : au-delà de 12 dB/oct, flancs raides
    inline bool hasQ (int t)     { return t != flatTilt; }
    inline bool canBeDynamic (int t) { return hasGain (t); }
    // bande dynamique en service : dynamique activée ET plage non nulle (une plage de 0 dB laisse la bande statique)
    inline bool dynActive (bool dyn, int t, double range) { return dyn && canBeDynamic (t) && std::abs (range) > 0.005; }

    // Pente continue : position 0..1 -> dB/oct (0 à 36 dB/oct sur 0..60 %, 36 à 48 sur 60..70 %, 48 à 96 sur 70..90 %,
    // puis « Brickwall »). Valeurs classiques au menu.
    constexpr double kBrickwall = 120.0;
    constexpr int kNumSlopes = 10;
    inline double slopeDbFromPos (double p)
    {
        p = std::clamp (p, 0.0, 1.0);
        if (p > 0.905) return kBrickwall;
        if (p <= 0.6) return 60.0 * p;
        if (p <= 0.7) return 36.0 + 120.0 * (p - 0.6);
        return std::min (96.0, 48.0 + 240.0 * (p - 0.7));
    }
    inline double slopePosFromDb (double db)
    {
        if (db >= kBrickwall - 1.0e-6) return 1.0;
        db = std::clamp (db, 0.0, 96.0);
        if (db <= 36.0) return db / 60.0;
        if (db <= 48.0) return 0.6 + (db - 36.0) / 120.0;
        return 0.7 + (db - 48.0) / 240.0;
    }
    inline double slopeMenuDb (int i) { static const double s[kNumSlopes] = { 6, 12, 18, 24, 30, 36, 48, 72, 96, kBrickwall }; return s[std::clamp (i, 0, kNumSlopes - 1)]; }
    inline bool isBrickwall (double db) { return db >= kBrickwall - 1.0e-6; }

    // Seuil de la dynamique : position 0..1 -> dB (−90 à −72 sur 0..10 %, −72 à −48 sur 10..20 %, −48 à 0 au-delà) ;
    // tout en haut : seuil automatique.
    inline bool threshIsAuto (double p) { return p >= 0.995; }
    inline double threshDbFromPos (double p)
    {
        p = std::clamp (p, 0.0, 1.0);
        if (p <= 0.1) return -90.0 + 180.0 * p;
        if (p <= 0.2) return -72.0 + 240.0 * (p - 0.1);
        return std::min (-0.6, -48.0 + 60.0 * (p - 0.2));
    }
    inline double threshPosFromDb (double db)
    {
        db = std::clamp (db, -90.0, -0.6);
        if (db <= -72.0) return (db + 90.0) / 180.0;
        if (db <= -48.0) return 0.1 + (db + 72.0) / 240.0;
        return 0.2 + (db + 48.0) / 60.0;
    }

    enum Placement { stereo = 0, left, right, mid, side, numPlacements };
    inline const char* placementName (int p) { static const char* n[numPlacements] = { "Stereo", "Left", "Right", "Mid", "Side" }; return n[std::clamp (p, 0, numPlacements - 1)]; }
    inline const char* placementShort (int p) { static const char* n[numPlacements] = { "ST", "L", "R", "M", "S" }; return n[std::clamp (p, 0, numPlacements - 1)]; }

    enum PhaseMode { zeroLatency = 0, analog, linearPhase, numModes };
    inline const char* modeName (int m) { static const char* n[numModes] = { "Zero Latency", "Analog", "Linear Phase" }; return n[std::clamp (m, 0, numModes - 1)]; }

    //------------------------------------------------------------------ caractère du mode Analog (comportement de console)
    //  Clean   : les réglages tels quels (Q constant).
    //  Crisp   : Q proportionnel au gain sur les cloches (courbes larges aux petits gains, Q affiché atteint
    //            vers ±18 dB) ; plateaux plus raides avec léger creux / bosse au point de bascule.
    //  Vintage : cloches ET plateaux s'élargissent aux petits gains, de façon plus douce que Crisp.
    enum AnalogFlavour { flavourClean = 0, flavourCrisp, flavourVintage, numFlavours };
    inline const char* flavourName (int f) { static const char* n[numFlavours] = { "Clean", "Crisp", "Vintage" }; return n[std::clamp (f, 0, numFlavours - 1)]; }
    inline const char* flavourShort (int f) { static const char* n[numFlavours] = { "ANALOG", "CRISP", "VINTAGE" }; return n[std::clamp (f, 0, numFlavours - 1)]; }

    constexpr double kShelfQExp = 0.47;               // plateaux : résonance = Q affiché ^ 0,47
    inline double flavourQ (int flavour, int type, double q, double db)
    {
        const double x = std::min (1.0, std::abs (db) / 18.0);           // part du gain maximal des deux consoles (±18 dB)
        switch (flavour)
        {
            case flavourCrisp:
                if (type == 0 /*bell*/)                 return q * (0.4 + 0.6 * std::pow (x, 0.8));
                if (type == 1 || type == 2 /*shelves*/) return q * std::pow (1.6, 1.0 / kShelfQExp);
                return q;
            case flavourVintage:
                if (type == 0) return q * (0.55 + 0.45 * x);
                if (type == 1 || type == 2) return q * std::pow (0.55 + 0.45 * x, 1.0 / kShelfQExp);
                return q;
            default: return q;
        }
    }

    //------------------------------------------------------------------ une section
    //  2e ordre : H(s) = m0 + (m1 s + m2) / (s² + k s + 1)
    //  1er ordre : H(s) = m0 + m2 / (1 + s)
    //  s = j f / fn en analogique ; en numérique, s = j tan(pi f / fs) / g
    struct Section
    {
        bool firstOrder = false;
        double fn = 1000.0;                               // fréquence propre analogique (Hz)
        double g = 0.0, k = 1.0, m0 = 1.0, m1 = 0.0, m2 = 0.0;
    };

    struct Design
    {
        int n = 0;
        Section s[kMaxSections];
    };

    inline double prewarp (double hz, double fs) { return std::tan (kPi * std::min (hz, fs * 0.4999) / fs); }

    // Conception analogique d'une bande : fréquence (Hz), gain (dB), Q, type, pente (index)
    //  Convention de Q (comme les grands égaliseurs de mixage) : le Q affiché vaut √2 fois le Q « classique »
    //  des filtres : Q = 1 donne une coupe Butterworth sans bosse, un plateau sans dépassement et une cloche
    //  d'une octave de large. Mesuré : cloches, plateaux, coupes, notch, passe-bande et tilt suivent tous ce
    //  rapport (écart < 0,1 dB sur toute la course de Q et de gain).
    constexpr double kQScale = 0.70710678118654752;

    // plateau haut de Butterworth d'ordre n (gain gHi en amplitude dans l'aigu, 1 dans le grave, moitié du gain
    // en dB à fc) : pôles et zéros de Butterworth placés de part et d'autre de fc
    inline void addButterShelf (Design& d, double fc, double gHi, int n)
    {
        const double rho = std::pow (gHi, -1.0 / n);                 // rayon des zéros / rayon des pôles
        const double wp = fc * std::pow (gHi, 1.0 / (2.0 * n));
        const double c2 = std::pow (gHi, 2.0 / n), c1 = std::pow (gHi, 1.0 / n);
        if (n & 1)
        {
            auto& s = d.s[d.n++]; s.firstOrder = true; s.fn = wp; s.m0 = c1; s.m2 = c1 * (rho - 1.0);
        }
        for (int i = 0; i < n / 2; ++i)
        {
            const double phi = kPi * (2.0 * i + 1.0) / (2.0 * n);
            const double k = 2.0 * std::sin (phi);
            auto& s = d.s[d.n++]; s.firstOrder = false; s.fn = wp; s.k = k;
            s.m0 = c2; s.m1 = c2 * (k * rho - k); s.m2 = c2 * (rho * rho - 1.0);
        }
    }

    // Cloche à pente > 12 dB/oct : cloche classique (part 1 − a du gain) + flancs raides (part a), ces derniers
    // faits de plateaux de Butterworth d'ordre n (non entier : deux ordres voisins se partagent le gain).
    inline void bellSteepParams (double slopeDb, double& a, double& n)
    {
        static const double S[] = { 12, 15, 16.9, 18.8, 20.6, 22.5, 24.4, 26.2, 30, 33.8, 39, 42.8, 46.5, 52.5, 60, 67.5, 75, 82.5, 90, 96, 120 };
        static const double A[] = { 0, 0.136, 0.241, 0.362, 0.481, 0.62, 0.72, 0.86, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
        static const double N[] = { 3, 3, 3, 3, 3.12, 3.3, 3.7, 4.0, 4.3, 4.9, 5.3, 5.8, 6.2, 7.1, 8.09, 8.9, 10.07, 11.06, 11.95, 12.3, 13.0 };
        constexpr int M = (int) (sizeof (S) / sizeof (S[0]));
        slopeDb = std::clamp (slopeDb, S[0], S[M - 1]);
        int i = 0; while (i < M - 2 && slopeDb > S[i + 1]) ++i;
        const double t = (slopeDb - S[i]) / (S[i + 1] - S[i]);
        a = A[i] + t * (A[i + 1] - A[i]); n = N[i] + t * (N[i + 1] - N[i]);
    }

    // plateau de Butterworth d'ordre n (grave si low), gain db, dont la paire la plus résonante est multipliée par res
    inline void addShelfOrder (Design& d, bool low, double fc, double db, int n, double res, double scale)
    {
        const double g = std::pow (10.0, db / 20.0), c = std::pow (g, 1.0 / n);
        const double up = std::pow (g, 1.0 / (2.0 * n));                   // écart des pôles et des zéros de part et d'autre de fc
        const int first = d.n;
        if (n & 1)
        {
            auto& s = d.s[d.n++]; s.firstOrder = true;
            if (low) { s.fn = fc / up; s.m0 = 1.0; s.m2 = c - 1.0; }
            else     { s.fn = fc * up; s.m0 = c;   s.m2 = 1.0 - c; }
        }
        for (int i = 0; i < n / 2; ++i)
        {
            const double theta = (n & 1) ? kPi * (i + 1) / n : kPi * (2 * i + 1) / (2.0 * n);
            const double k = 2.0 * std::cos (theta) / (i == n / 2 - 1 ? res : 1.0);
            const double c2 = c * c;
            auto& s = d.s[d.n++]; s.firstOrder = false; s.k = k;
            if (low) { s.fn = fc / up; s.m0 = 1.0; s.m1 = k * (c - 1.0);       s.m2 = c2 - 1.0; }
            else     { s.fn = fc * up; s.m0 = c2;  s.m1 = k * (1.0 - c) * c;   s.m2 = 1.0 - c2; }
        }
        if (scale != 1.0) { auto& s = d.s[first]; s.m0 *= scale; s.m1 *= scale; s.m2 *= scale; }
    }

    // ordre (non entier) d'un plateau selon la pente : 6 dB/oct = ordre 1 ; Brickwall = ordre 16
    inline double shelfOrder (double slopeDb) { return isBrickwall (slopeDb) ? 16.0 : std::max (1.0, slopeDb / 6.0); }
    inline void splitOrder (double n, int& l, double& fr) { l = (int) std::floor (n + 1.0e-6); fr = n - l; if (fr < 1.0e-3) fr = 0.0; }

    // plateau à pente continue : deux ordres voisins se partagent le gain
    inline void addShelfSlope (Design& d, bool low, double fc, double db, double qShown, double slopeDb, double scale = 1.0)
    {
        const double res = std::pow (qShown, kShelfQExp);
        int l; double fr; splitOrder (shelfOrder (slopeDb), l, fr);
        addShelfOrder (d, low, fc, db * (1.0 - fr), l, res, scale);
        if (fr > 0.0) addShelfOrder (d, low, fc, db * fr, l + 1, res, 1.0);
    }

    // Pente intermédiaire d'une coupe (ordre entre l et l + 1, part fr) : ordre l retouché plus un pôle et un zéro.
    //  l >= 2 : { zéro, pôle, résonance } ; l = 1 : une seule section s (s + z) / (s² + k s + w²), { z, k, w }.
    inline void cutFraction (int l, double fr, double& a, double& b, double& c)
    {
        static const float T[15][11][3] = {
            { { 1.204f, 2.202f, 1.129f }, { 1.095f, 2.094f, 1.112f }, { 0.989f, 1.992f, 1.094f }, { 0.885f, 1.895f, 1.076f }, { 0.784f, 1.805f, 1.057f }, { 0.685f, 1.723f, 1.039f }, { 0.588f, 1.648f, 1.021f }, { 0.492f, 1.582f, 1.004f }, { 0.397f, 1.526f, 0.988f }, { 0.299f, 1.479f, 0.976f }, { 0.191f, 1.444f, 0.971f } },
            { { 0.999f, 1.059f, 1.029f }, { 0.955f, 1.078f, 1.060f }, { 0.903f, 1.091f, 1.095f }, { 0.839f, 1.093f, 1.132f }, { 0.760f, 1.078f, 1.167f }, { 0.667f, 1.043f, 1.198f }, { 0.570f, 1.000f, 1.224f }, { 0.478f, 0.966f, 1.248f }, { 0.390f, 0.945f, 1.274f }, { 0.300f, 0.936f, 1.303f }, { 0.199f, 0.945f, 1.341f } },
            { { 0.825f, 0.874f, 1.024f }, { 0.780f, 0.880f, 1.050f }, { 0.732f, 0.884f, 1.077f }, { 0.681f, 0.886f, 1.105f }, { 0.626f, 0.887f, 1.135f }, { 0.567f, 0.887f, 1.165f }, { 0.505f, 0.887f, 1.196f }, { 0.440f, 0.887f, 1.228f }, { 0.369f, 0.889f, 1.262f }, { 0.289f, 0.897f, 1.300f }, { 0.192f, 0.913f, 1.344f } },
            { { 0.703f, 0.746f, 1.021f }, { 0.666f, 0.754f, 1.043f }, { 0.626f, 0.761f, 1.067f }, { 0.584f, 0.768f, 1.091f }, { 0.540f, 0.775f, 1.118f }, { 0.492f, 0.783f, 1.145f }, { 0.441f, 0.791f, 1.175f }, { 0.385f, 0.801f, 1.206f }, { 0.322f, 0.812f, 1.240f }, { 0.248f, 0.826f, 1.278f }, { 0.147f, 0.845f, 1.320f } },
            { { 0.606f, 0.646f, 1.019f }, { 0.573f, 0.654f, 1.039f }, { 0.538f, 0.663f, 1.059f }, { 0.500f, 0.672f, 1.082f }, { 0.460f, 0.681f, 1.105f }, { 0.417f, 0.691f, 1.130f }, { 0.369f, 0.702f, 1.157f }, { 0.316f, 0.714f, 1.186f }, { 0.253f, 0.728f, 1.217f }, { 0.171f, 0.744f, 1.251f }, { 0.000f, 0.774f, 1.295f } },
            { { 0.517f, 0.555f, 1.017f }, { 0.485f, 0.564f, 1.035f }, { 0.451f, 0.573f, 1.054f }, { 0.415f, 0.583f, 1.074f }, { 0.376f, 0.593f, 1.095f }, { 0.333f, 0.604f, 1.117f }, { 0.284f, 0.616f, 1.142f }, { 0.225f, 0.629f, 1.167f }, { 0.145f, 0.643f, 1.195f }, { 0.000f, 0.675f, 1.232f }, { 0.000f, 0.756f, 1.294f } },
            { { 0.427f, 0.466f, 1.016f }, { 0.395f, 0.475f, 1.032f }, { 0.361f, 0.485f, 1.049f }, { 0.323f, 0.495f, 1.067f }, { 0.280f, 0.506f, 1.086f }, { 0.230f, 0.518f, 1.107f }, { 0.166f, 0.530f, 1.128f }, { 0.052f, 0.543f, 1.151f }, { 0.000f, 0.599f, 1.188f }, { 0.000f, 0.664f, 1.233f }, { 0.000f, 0.732f, 1.284f } },
            { { 0.330f, 0.372f, 1.014f }, { 0.295f, 0.383f, 1.029f }, { 0.255f, 0.393f, 1.045f }, { 0.208f, 0.404f, 1.061f }, { 0.146f, 0.416f, 1.079f }, { 0.000f, 0.429f, 1.097f }, { 0.000f, 0.481f, 1.124f }, { 0.000f, 0.535f, 1.154f }, { 0.000f, 0.590f, 1.188f }, { 0.000f, 0.646f, 1.227f }, { 0.000f, 0.705f, 1.269f } },
            { { 0.211f, 0.265f, 1.013f }, { 0.160f, 0.277f, 1.027f }, { 0.082f, 0.290f, 1.041f }, { 0.000f, 0.328f, 1.058f }, { 0.000f, 0.378f, 1.078f }, { 0.000f, 0.428f, 1.100f }, { 0.000f, 0.477f, 1.125f }, { 0.000f, 0.526f, 1.153f }, { 0.000f, 0.576f, 1.183f }, { 0.000f, 0.626f, 1.217f }, { 0.000f, 0.678f, 1.253f } },
            { { 0.000f, 0.152f, 1.013f }, { 0.000f, 0.220f, 1.027f }, { 0.000f, 0.276f, 1.042f }, { 0.000f, 0.328f, 1.060f }, { 0.000f, 0.376f, 1.079f }, { 0.000f, 0.423f, 1.100f }, { 0.000f, 0.468f, 1.123f }, { 0.000f, 0.514f, 1.148f }, { 0.000f, 0.559f, 1.175f }, { 0.000f, 0.605f, 1.205f }, { 0.000f, 0.651f, 1.236f } },
            { { 0.000f, 0.152f, 1.013f }, { 0.000f, 0.219f, 1.027f }, { 0.000f, 0.275f, 1.043f }, { 0.000f, 0.324f, 1.060f }, { 0.000f, 0.370f, 1.078f }, { 0.000f, 0.415f, 1.098f }, { 0.000f, 0.458f, 1.119f }, { 0.000f, 0.500f, 1.142f }, { 0.000f, 0.542f, 1.166f }, { 0.000f, 0.583f, 1.192f }, { 0.000f, 0.624f, 1.219f } },
            { { 0.000f, 0.151f, 1.013f }, { 0.000f, 0.217f, 1.027f }, { 0.000f, 0.271f, 1.042f }, { 0.000f, 0.319f, 1.059f }, { 0.000f, 0.363f, 1.076f }, { 0.000f, 0.405f, 1.094f }, { 0.000f, 0.445f, 1.114f }, { 0.000f, 0.485f, 1.135f }, { 0.000f, 0.523f, 1.156f }, { 0.000f, 0.561f, 1.179f }, { 0.000f, 0.599f, 1.203f } },
            { { 0.000f, 0.149f, 1.013f }, { 0.000f, 0.214f, 1.027f }, { 0.000f, 0.266f, 1.041f }, { 0.000f, 0.312f, 1.057f }, { 0.000f, 0.354f, 1.073f }, { 0.000f, 0.394f, 1.090f }, { 0.000f, 0.432f, 1.108f }, { 0.000f, 0.469f, 1.127f }, { 0.000f, 0.505f, 1.146f }, { 0.000f, 0.540f, 1.166f }, { 0.000f, 0.575f, 1.187f } },
            { { 0.000f, 0.146f, 1.013f }, { 0.000f, 0.210f, 1.026f }, { 0.000f, 0.260f, 1.040f }, { 0.000f, 0.305f, 1.054f }, { 0.000f, 0.345f, 1.069f }, { 0.000f, 0.383f, 1.085f }, { 0.000f, 0.419f, 1.102f }, { 0.000f, 0.453f, 1.119f }, { 0.000f, 0.487f, 1.136f }, { 0.000f, 0.519f, 1.154f }, { 0.000f, 0.551f, 1.173f } },
            { { 0.000f, 0.143f, 1.012f }, { 0.000f, 0.205f, 1.025f }, { 0.000f, 0.254f, 1.038f }, { 0.000f, 0.296f, 1.051f }, { 0.000f, 0.335f, 1.066f }, { 0.000f, 0.371f, 1.080f }, { 0.000f, 0.405f, 1.095f }, { 0.000f, 0.438f, 1.111f }, { 0.000f, 0.469f, 1.127f }, { 0.000f, 0.500f, 1.143f }, { 0.000f, 0.529f, 1.159f } },
        };
        l = std::clamp (l, 1, 15); const auto& r = T[l - 1];
        const double x = (l == 1 ? std::pow (std::clamp (fr, 0.0, 1.0), 1.26) : std::clamp (fr, 0.0, 1.0)) * 12.0;
        if (x <= 1.0)                                                       // vers l'ordre l pur : le zéro rejoint le pôle
        {
            if (l == 1) { const double z = 1.313 + x * (r[0][0] - 1.313); a = z; b = 2.313 + x * (r[0][1] - 2.313); c = 1.1459 + x * (r[0][2] - 1.1459); }
            else        { a = r[0][0]; b = r[0][0] + x * (r[0][1] - r[0][0]); c = 1.0 + x * (r[0][2] - 1.0); }
            return;
        }
        const int i = std::clamp ((int) x - 1, 0, 9); const double t = x - 1.0 - i;
        a = std::max (0.0, r[i][0] + t * (r[i + 1][0] - r[i][0])); b = r[i][1] + t * (r[i + 1][1] - r[i][1]); c = r[i][2] + t * (r[i + 1][2] - r[i][2]);
    }

    constexpr int kGentleSteps = 12;         // pentes de 0 à 6 dB/oct : ordre 1 redressé d'octave en octave
    inline double gentleFirst (double slopeDb) { return std::min (1.5, 0.5 + 0.25 * slopeDb); }   // octaves entre la coupure et le premier palier

    // section générale (n2 s² + n1 s + n0) / (d2 s² + d1 s + d0), s relatif à hz
    inline void addGeneral (Design& d, double hz, double n2, double n1, double n0, double d2, double d1, double d0)
    {
        const double rho = std::sqrt (d0 / d2);
        auto& s = d.s[d.n++]; s.firstOrder = false; s.fn = hz * rho; s.k = d1 * rho / d0;
        s.m0 = n2 * rho * rho / d0; s.m1 = n1 * rho / d0 - s.m0 * s.k; s.m2 = n0 / d0 - s.m0;
    }

    // Passe-bande de pente continue : coupe-haut d'ordre pente / 12 transposé en passe-bande (Q classique q)
    inline double bandPassOrder (double slopeDb) { return isBrickwall (slopeDb) ? 8.0 : slopeDb / 12.0; }
    inline void addBandPass (Design& d, double hz, double q, double slopeDb)
    {
        const double n = bandPassOrder (slopeDb);
        // (1 + z s) / (1 + p s) du prototype, en passe-bande
        auto lift = [&] (double z, double p) { addGeneral (d, hz, z * q, 1.0, z * q, p * q, 1.0, p * q); };
        // paire de pôles du prototype P² / (s² + k P s + P²), en passe-bande ; num(s) = 1 + z s sur la première section
        auto pair = [&] (double P, double k, double z)
        {
            if (k * k >= 4.0)                                               // deux pôles réels
            {
                const double r = std::sqrt (k * k * 0.25 - 1.0), p1 = P * (k * 0.5 - r), p2 = P * (k * 0.5 + r);
                addGeneral (d, hz, z * q, 1.0, z * q, q / p1, 1.0, q / p1);
                addGeneral (d, hz, 0.0, 1.0, 0.0, q / p2, 1.0, q / p2);
                return;
            }
            const std::complex<double> pole (-P * k * 0.5, P * std::sqrt (std::max (0.0, 1.0 - k * k * 0.25)));
            const auto b = pole / q, disc = std::sqrt (b * b - 4.0);
            auto s1 = (b + disc) * 0.5; if (std::abs (s1) < 1.0) s1 = (b - disc) * 0.5;   // |s1| >= 1, l'autre pôle est 1 / s1
            const auto s2 = 1.0 / s1;
            // numérateur total (P s / q)², partagé en coupe-haut (paire aiguë) et coupe-bas (paire grave) : chaque section
            // garde un gain proche de 1, même quand la bande couvre tout le spectre
            const double g = P / (q * std::norm (s1));
            if (z == 0.0) addGeneral (d, hz, 0.0, 0.0, std::norm (s1), 1.0, -2.0 * s1.real(), std::norm (s1));
            else          { const double c = P / q; addGeneral (d, hz, z * q * c, c, z * q * c, 1.0, -2.0 * s1.real(), std::norm (s1)); addGeneral (d, hz, 0.0, c, 0.0, 1.0, -2.0 * s2.real(), std::norm (s2)); return; }
            addGeneral (d, hz, P / q * g, 0.0, 0.0, 1.0, -2.0 * s2.real(), std::norm (s2));
        };
        auto order = [&] (int m, double res)
        {
            if (m & 1) addGeneral (d, hz, 0.0, 1.0, 0.0, q, 1.0, q);
            for (int i = 0; i < m / 2; ++i)
            {
                const double theta = (m & 1) ? kPi * (i + 1) / m : kPi * (2 * i + 1) / (2.0 * m);
                pair (1.0, 2.0 * std::cos (theta) / (i == m / 2 - 1 ? res : 1.0), 0.0);
            }
        };
        if (n < 1.0 - 1.0e-6)
        {
            order (1, 1.0);
            const double r = std::pow (10.0, 6.0205999 * (1.0 - n) / 40.0), first = gentleFirst (n * 6.0);
            for (int i = 0; i < kGentleSteps; ++i) { const double f = std::pow (2.0, i + first); lift (r / f, 1.0 / (r * f)); }
            return;
        }
        int l; double fr; splitOrder (n, l, fr);
        if (fr == 0.0) { order (l, 1.0); return; }
        double a, b, c; cutFraction (l, fr, a, b, c);
        if (l == 1) { pair (1.0 / c, b / c, a); return; }                    // (1 + z s) / (1 + k s + w² s²)
        order (l, c); lift (a, b);
    }

    // clé de structure (nombre et nature des sections) : tant qu'elle ne change pas, les coefficients glissent sans coupure
    inline int slopeKey (int type, double slopeDb)
    {
        if (type == 0 /*bell*/)
        {
            if (slopeDb <= 12.0 + 1.0e-3) return 0;
            double a, n; bellSteepParams (slopeDb, a, n);
            return 100 + (int) std::floor (n);
        }
        if (type == 1 || type == 2 || type == 7 /*plateaux, tilt*/) { int l; double fr; splitOrder (shelfOrder (slopeDb), l, fr); return 200 + l * 2 + (fr > 0.0 ? 1 : 0); }
        if (type == 6 /*passe-bande*/)
        {
            const double n = bandPassOrder (slopeDb); if (n < 1.0 - 1.0e-6) return n < 0.004 ? 300 : 301;
            int l; double fr; splitOrder (n, l, fr); return 302 + l * 2 + (fr > 0.0 ? 1 : 0);
        }
        if (type == 3 || type == 4 /*cuts*/)
        {
            if (isBrickwall (slopeDb)) return 90;
            const double n = slopeDb / 6.0; if (n < 1.0 - 1.0e-6) return n < 0.008 ? 1 : 2;
            int l; double fr; splitOrder (n, l, fr); return 3 + l * 2 + (fr > 0.0 ? 1 : 0);
        }
        return 0;
    }

    // Conception analogique d'une bande : fréquence (Hz), gain (dB), Q affiché, type, pente (index)
    inline Design designAnalog (int type, double hz, double db, double qShown, double slopeDb)
    {
        Design d;
        qShown = std::clamp (qShown, 0.025, 40.0);
        const double q = qShown * kQScale;
        const double A = std::pow (10.0, db / 40.0);
        auto add2 = [&] (double fn, double k, double m0, double m1, double m2)
        {
            auto& s = d.s[d.n++]; s.firstOrder = false; s.fn = fn; s.k = k; s.m0 = m0; s.m1 = m1; s.m2 = m2;
        };
        switch (type)
        {
            case bell:
            {
                if (slopeDb <= 12.0 + 1.0e-3 || std::abs (db) < 1.0e-6)
                {
                    add2 (hz, 1.0 / (q * A), 1.0, (1.0 / (q * A)) * (A * A - 1.0), 0.0);
                    break;
                }
                double a, n; bellSteepParams (slopeDb, a, n);
                // part classique (toujours présente, éventuellement à 0 dB : la structure reste la même)
                const double Ab = std::pow (10.0, db * (1.0 - a) / 40.0);
                add2 (hz, 1.0 / (q * Ab), 1.0, (1.0 / (q * Ab)) * (Ab * Ab - 1.0), 0.0);
                // flancs raides : plateaux de Butterworth aux bords de la bande (bords d'une cloche classique de même Q)
                const double h = 0.5 / q, r = std::sqrt (1.0 + h * h);
                const int lo = (int) std::floor (n); const double fr = n - lo;
                for (int j = 0; j < 2; ++j)
                {
                    const double G = std::pow (10.0, db * a * (j == 0 ? 1.0 - fr : fr) / 20.0);
                    addButterShelf (d, hz * (r - h), G, lo + j);
                    addButterShelf (d, hz * (r + h), 1.0 / G, lo + j);
                }
                break;
            }
            case lowShelf:  addShelfSlope (d, true,  hz, db, qShown, slopeDb); break;
            case highShelf: addShelfSlope (d, false, hz, db, qShown, slopeDb); break;
            case notch:     add2 (hz, 1.0 / q, 1.0, -1.0 / q, 0.0); break;
            case bandPass:  if (bandPassOrder (slopeDb) >= 0.004) addBandPass (d, hz, q, slopeDb); break;   // pente 0 : plat
            case allPass:   add2 (hz, 1.0 / q, 1.0, -2.0 / q, 0.0); break;
            case tiltShelf:                                        // -gain dans le grave, +gain dans l'aigu, pivot sur la fréquence
                addShelfSlope (d, false, hz, 2.0 * db, qShown, slopeDb, std::pow (10.0, -db / 20.0));
                break;
            case flatTilt:                                         // droite de gain/5 dB par octave sur tout le spectre, 0 dB à la fréquence
            {
                constexpr int N = 14; constexpr double f0 = 4.0;           // un plateau d'ordre 1 par octave, de 4 Hz à 65 kHz
                const double step = db / 5.0, h = std::pow (10.0, step / 20.0);
                const double c = std::pow (10.0, -step * std::log2 (hz / f0) / 20.0);
                for (int i = 0; i < N; ++i)
                {
                    const double fc = f0 * std::pow (2.0, i + 0.5);
                    auto& s = d.s[d.n++]; s.firstOrder = true; s.fn = fc * std::sqrt (h);
                    const double sc = i == 0 ? c : 1.0;
                    s.m0 = sc * h; s.m2 = sc * (1.0 - h);
                }
                break;
            }
            case lowCut:
            case highCut:
            {
                const bool hp = type == lowCut;
                const bool wall = isBrickwall (slopeDb);
                const double n = wall ? kBrickwall / 6.0 : slopeDb / 6.0;
                if (n < 0.008) break;                                // pente 0 : la bande ne fait rien
                // un pôle et un zéro : (s + z) / (s + p) en coupe-bas, symétrique en coupe-haut
                auto poleZero = [&] (double z, double p)
                {
                    auto& s = d.s[d.n++]; s.firstOrder = true; const double r = z / p;
                    if (hp) { s.fn = hz * p; s.m0 = 1.0; s.m2 = r - 1.0; }
                    else    { s.fn = hz / p; s.m0 = r;   s.m2 = 1.0 - r; }
                };
                auto order = [&] (int m, double res)
                {
                    if (m & 1) poleZero (0.0, 1.0);
                    for (int i = 0; i < m / 2; ++i)
                    {
                        const double theta = (m & 1) ? kPi * (i + 1) / m : kPi * (2 * i + 1) / (2.0 * m);
                        const double k = 2.0 * std::cos (theta) / (i == m / 2 - 1 ? res : 1.0);   // la résonance sur la section la plus aiguë
                        if (hp) add2 (hz, k, 1.0, -k, -1.0);
                        else    add2 (hz, k, 0.0, 0.0, 1.0);
                    }
                };
                if (n < 1.0 - 1.0e-6)                                // 0 à 6 dB/oct : ordre 1 redressé d'octave en octave
                {
                    order (1, 1.0);
                    const double r = std::pow (10.0, 6.0205999 * (1.0 - n) / 40.0), first = gentleFirst (slopeDb);
                    for (int i = 0; i < kGentleSteps; ++i) { const double f = std::pow (2.0, -(i + first)); poleZero (f * r, f / r); }
                    break;
                }
                int l; double fr; splitOrder (n, l, fr);
                const double res = wall ? std::pow (qShown, 2.0 / l) : qShown;   // Q affiché = 1 : Butterworth pur
                if (fr == 0.0) { order (l, res); break; }
                double a, b, c; cutFraction (l, fr, a, b, c);
                if (l == 1)
                {
                    const double k = b / c / std::pow (res, std::pow (fr, 2.6));
                    if (hp) add2 (hz * c, k, 1.0, a / c - k, -1.0);
                    else    add2 (hz / c, k, 0.0, a / c, 1.0);
                    break;
                }
                order (l, res * c); poleZero (a, b);
                break;
            }
            default: break;
        }
        return d;
    }

    // réponse analogique exacte d'une section / d'une conception (f en Hz)
    inline std::complex<double> sectionAnalog (const Section& s, double f)
    {
        const std::complex<double> sj (0.0, f / s.fn);
        if (s.firstOrder) return s.m0 + s.m2 / (1.0 + sj);
        return s.m0 + (s.m1 * sj + s.m2) / (sj * sj + s.k * sj + 1.0);
    }
    inline double analogMag2 (const Design& d, double f)
    {
        double m = 1.0;
        for (int i = 0; i < d.n; ++i) m *= std::norm (sectionAnalog (d.s[i], f));
        return m;
    }

    //------------------------------------------------------------------ passage en numérique
    // bilinéaire (Zero Latency)
    inline void toBilinear (Design& d, double fs)
    {
        for (int i = 0; i < d.n; ++i) d.s[i].g = prewarp (d.s[i].fn, fs);
    }

    // biquad numérique (a0 = 1) -> SVF équivalent exact
    inline void biquadToSvf (Section& s, double b0, double b1, double b2, double a1, double a2)
    {
        const double g = std::sqrt (std::max (1.0e-18, (1.0 + a1 + a2) / std::max (1.0e-18, 1.0 - a1 + a2)));
        const double D = 4.0 / std::max (1.0e-18, 1.0 - a1 + a2);
        const double k = (1.0 - a2) * D / (2.0 * g);
        const double X = D * (b0 + b2) * 0.5, Y = D * b1 * 0.5;
        const double N0 = (X + Y) * 0.5 / (g * g), N2 = (X - Y) * 0.5, N1 = D * (b0 - b2) * 0.5 / g;
        s.g = g; s.k = k; s.m0 = N2; s.m1 = N1 - N2 * k; s.m2 = N0 - N2;
    }

    //------------------------------------------------------------------ mode « Analog » : sections appariées au module analogique
    //  Plusieurs façons d'apparier une section ; pour chaque section on garde celle qui colle le mieux
    //  au prototype analogique (écart mesuré de 20 Hz à Nyquist). Écart typique < 0,1 dB, et < 0,8 dB pour
    //  une cloche ou un plateau extrême à 18 kHz (contre plusieurs dizaines de dB en bilinéaire).
    struct BQ { double b0, b1, b2, a1, a2; };

    inline void polesOf (double k, double w0, double& a1, double& a2)     // pôles analogiques transposés exactement
    {
        const double z = k * 0.5;
        a1 = z <= 1.0 ? -2.0 * std::exp (-z * w0) * std::cos (std::sqrt (1.0 - z * z) * w0)
                      : -2.0 * std::exp (-z * w0) * std::cosh (std::sqrt (z * z - 1.0) * w0);
        a2 = std::exp (-2.0 * z * w0);
    }
    inline double phi1 (double w) { const double v = std::sin (w * 0.5); return v * v; }

    // zéros : module apparié à 0 Hz, à fn et à Nyquist
    inline BQ match3 (const Section& s, double fs, double a1, double a2, double w0)
    {
        const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
        const double p1 = phi1 (w0), p0 = 1 - p1, p2 = 4 * p0 * p1;
        const double H0 = std::norm (s.m0 + s.m2), HN = std::norm (sectionAnalog (s, fs * 0.5)), HW = std::norm (sectionAnalog (s, w0 * fs / (2 * kPi)));
        const double B0 = H0 * A0, B1 = HN * A1, B2 = (HW * (A0 * p0 + A1 * p1 + A2 * p2) - B0 * p0 - B1 * p1) / std::max (1e-30, p2);
        const double sB0 = std::sqrt (B0), sB1 = std::sqrt (B1), W = 0.5 * (sB0 + sB1), b1 = 0.5 * (sB0 - sB1);
        const double b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2))), b2 = W - b0;
        return { b0, b1, b2, a1, a2 };
    }
    // zéros : moindres carrés sur l'écart relatif (0 Hz exact)
    inline bool fitNum (const Section& s, double fs, double a1, double a2, double w0, BQ& out)
    {
        const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
        const double B0 = std::norm (s.m0 + s.m2) * A0;
        double S11 = 0, S12 = 0, S22 = 0, R1 = 0, R2 = 0;
        constexpr int M = 48;
        const double wlo = std::max (1e-4, w0 * 0.1);
        const double step = std::pow (kPi / wlo, 1.0 / (M - 1));
        // |H(jΩ)|² en réel (sans nombres complexes) : N = m0 s² + (m0 k + m1) s + m0 + m2
        const double n2 = s.m0, n1 = s.m0 * s.k + s.m1, n0 = s.m0 + s.m2, toOmega = fs / (2 * kPi * s.fn);
        double w = wlo;
        for (int i = 0; i < M; ++i, w *= step)
        {
            const double p1 = phi1 (w), p0 = 1 - p1, p2 = 4 * p0 * p1;
            const double om = w * toOmega, om2 = om * om;
            const double nr = n0 - n2 * om2, ni = n1 * om, dr = 1.0 - om2, di = s.k * om;
            const double T = (nr * nr + ni * ni) / (dr * dr + di * di) * (A0 * p0 + A1 * p1 + A2 * p2);
            if (T < 1e-20) continue;
            const double wt = 1.0 / (T * T), y = T - B0 * p0;
            S11 += p1 * p1 * wt; S12 += p1 * p2 * wt; S22 += p2 * p2 * wt; R1 += p1 * y * wt; R2 += p2 * y * wt;
        }
        const double det = S11 * S22 - S12 * S12;
        if (std::abs (det) < 1e-300) return false;
        const double B1 = (R1 * S22 - R2 * S12) / det, B2 = (S11 * R2 - S12 * R1) / det;
        if (B1 < 0) return false;
        const double sB0 = std::sqrt (B0), sB1 = std::sqrt (B1), W = 0.5 * (sB0 + sB1), b1 = 0.5 * (sB0 - sB1);
        if (W * W + B2 < 0) return false;
        const double b0 = 0.5 * (W + std::sqrt (W * W + B2));
        out = { b0, b1, W - b0, a1, a2 };
        return true;
    }
    // section inverse (pour une section qui creuse : on apparie l'inverse, dont les pôles sont bien placés)
    inline Section inverseAnalog (const Section& s)
    {
        const double n2 = s.m0, n1 = s.m0 * s.k + s.m1, n0 = s.m0 + s.m2;
        const double r = std::sqrt (n0 / n2);
        Section o; o.firstOrder = false; o.fn = s.fn * r; o.k = n1 / std::sqrt (n0 * n2);
        o.m0 = r * r / n0; o.m1 = s.k * r / n0 - o.m0 * o.k; o.m2 = 1.0 / n0 - o.m0;
        return o;
    }
    inline bool isCutSection (const Section& s)
    {
        const double n2 = s.m0, n0 = s.m0 + s.m2, n1 = s.m0 * s.k + s.m1;
        return ! s.firstOrder && n2 > 1e-9 && n0 > 1e-9 && n1 > 1e-12 && std::abs (sectionAnalog (s, s.fn)) < 0.999;
    }
    inline bool isHpSection (const Section& s)    { return ! s.firstOrder && std::abs (s.m0 - 1) < 1e-9 && std::abs (s.m2 + 1) < 1e-9 && std::abs (s.m1 + s.k) < 1e-9; }
    inline bool isLpSection (const Section& s)    { return ! s.firstOrder && s.m0 == 0.0 && s.m1 == 0.0; }
    inline bool isNotchSection (const Section& s) { return ! s.firstOrder && s.m0 > 0 && s.m0 + s.m2 > 0 && std::abs (s.m0 * s.k + s.m1) < 1e-12; }

    enum MatchKind { mkBilinear = 0, mkMatch3, mkInvMatch3, mkInvFit, mkFit, mkHpNyq, mkHpW0, mkNotch, mkLpV, mkNumKinds };

    // zéros résonants plus graves que les pôles (plateau haut à Q élevé) : l'inverse de la section s'apparie bien mieux
    inline bool hasDip (const Section& s)
    {
        const double z1 = s.m0 * s.k + s.m1, z0 = s.m0 + s.m2;
        return ! s.firstOrder && s.m0 > 0.0 && z0 > 0.0 && z0 < s.m0 && z1 > 0.0 && z1 * z1 < s.m0 * z0;
    }

    inline bool kindApplies (const Section& s, int kind)
    {
        if (s.firstOrder) return kind == mkBilinear || kind == mkMatch3 || (kind == mkInvMatch3 && s.m0 > 0.0 && s.m0 + s.m2 > 0.0);
        switch (kind)
        {
            case mkInvMatch3: case mkInvFit: return isCutSection (s) || hasDip (s);
            case mkHpNyq: case mkHpW0:       return isHpSection (s);
            case mkNotch:                    return isNotchSection (s);
            case mkLpV:                      return isLpSection (s);
            default:                         return true;
        }
    }

    // une section numérique pour une façon d'apparier ; false si elle ne convient pas
    inline bool matchAs (Section& s, double fs, int kind)
    {
        if (kind == mkBilinear) { s.g = prewarp (s.fn, fs); return true; }
        if (s.firstOrder)
        {
            const bool inv = kind == mkInvMatch3;                           // l'inverse : son pôle est le zéro de la section
            const double w0 = std::min (2.0 * kPi * s.fn * (inv ? (s.m0 + s.m2) / s.m0 : 1.0) / fs, 0.97 * kPi);
            double a1 = -std::exp (-w0);
            double H0 = std::abs (s.m0 + s.m2), HN = std::abs (sectionAnalog (s, fs * 0.5));
            if (inv) { H0 = 1.0 / H0; HN = 1.0 / HN; }
            const double sB0 = H0 * (1.0 + a1), sB1 = HN * (1.0 - a1);
            double b0 = 0.5 * (sB0 + sB1), b1 = 0.5 * (sB0 - sB1);
            if (inv)
            {
                if (std::abs (b0) < 1.0e-15 || std::abs (b1) >= 0.9999 * std::abs (b0)) return false;
                const double pa = b1 / b0, nb = a1 / b0; b0 = 1.0 / b0; b1 = nb; a1 = pa;
            }
            const double g = (1.0 + a1) / (1.0 - a1);
            const double N0 = (b0 + b1) * (1.0 + g) * 0.5 / g, N1 = (b0 - b1) * (1.0 + g) * 0.5;
            s.g = g; s.m0 = N1; s.m2 = N0 - N1;
            return true;
        }
        const bool inv = kind == mkInvMatch3 || kind == mkInvFit;
        const Section t = inv ? inverseAnalog (s) : s;
        const double w0 = std::min (2.0 * kPi * t.fn / fs, 0.97 * kPi);
        double a1, a2; polesOf (t.k, w0, a1, a2);
        BQ q;
        switch (kind)
        {
            case mkFit: case mkInvFit: if (! fitNum (t, fs, a1, a2, w0, q)) return false; break;
            case mkHpNyq: { const double c = std::abs (sectionAnalog (t, fs * 0.5)) * (1 - a1 + a2) / 4.0; q = { c, -2 * c, c, a1, a2 }; break; }
            case mkHpW0:
            {
                const double p1 = phi1 (w0), p0 = 1 - p1, p2 = 4 * p0 * p1;
                const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
                const double c = std::sqrt (std::norm (sectionAnalog (t, w0 * fs / (2 * kPi))) * (A0 * p0 + A1 * p1 + A2 * p2)) / (4 * p1);
                q = { c, -2 * c, c, a1, a2 }; break;
            }
            case mkNotch:
            {
                const double wz = std::min (2.0 * kPi * t.fn * std::sqrt ((t.m0 + t.m2) / t.m0) / fs, 0.999 * kPi);
                const double c = std::abs (t.m0 + t.m2) * (1 + a1 + a2) / std::max (1e-12, 2.0 - 2.0 * std::cos (wz));
                q = { c, -2.0 * std::cos (wz) * c, c, a1, a2 }; break;
            }
            case mkLpV:
            {
                const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
                const double p1 = phi1 (w0), p0 = 1 - p1, p2 = 4 * p0 * p1;
                const double B0 = A0 * std::norm (t.m0 + t.m2), R1 = (A0 * p0 + A1 * p1 + A2 * p2) * std::norm (sectionAnalog (t, w0 * fs / (2 * kPi)));
                const double B1 = std::max (0.0, (R1 - B0 * p0) / p1);
                const double b0 = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
                q = { b0, std::sqrt (B0) - b0, 0.0, a1, a2 }; break;
            }
            default: q = match3 (t, fs, a1, a2, w0); break;
        }
        if (inv)
        {
            if (std::abs (q.b0) < 1e-15) return false;
            q = { 1.0 / q.b0, q.a1 / q.b0, q.a2 / q.b0, q.b1 / q.b0, q.b2 / q.b0 };
            if (std::abs (q.a2) >= 0.9999 || std::abs (q.a1) >= 1.0 + q.a2) return false;   // zéros hors du cercle : inverse instable
        }
        biquadToSvf (s, q.b0, q.b1, q.b2, q.a1, q.a2);
        return std::isfinite (s.g) && std::isfinite (s.k) && std::isfinite (s.m0) && std::isfinite (s.m1) && std::isfinite (s.m2) && s.k > 0;
    }

    inline double sectionError (const Section& an, const Section& dg, double fs)
    {
        double e = 0.0;
        // 32 points répartis de 20 Hz à 20 kHz, plus 7 points serrés autour de la fréquence propre
        // (une résonance étroite, Q élevé, tomberait sinon entre deux points)
        static const double around[7] = { 0.85, 0.92, 0.97, 1.0, 1.03, 1.08, 1.17 };
        const double qn = an.firstOrder ? 1.0 : std::max (1.0, 1.0 / std::max (1e-3, an.k));
        // même chose autour du creux éventuel (zéros résonants)
        const double z2 = an.m0, z1 = an.m0 * an.k + an.m1, z0 = an.m0 + an.m2;
        const bool dip = ! an.firstOrder && z2 * z0 > 0.0;
        const double fz = dip ? an.fn * std::sqrt (z0 / z2) : 0.0, qz = dip ? std::sqrt (z0 * z2) / std::max (1.0e-3 * std::sqrt (z0 * z2), std::abs (z1)) : 0.0;
        const int num = dip && qz > 0.8 ? 46 : 39;
        const double top = std::max (std::abs (an.m0), std::abs (z0)), floor = 0.01 * std::max (1.0e-9, top);
        for (int i = 0; i < num; ++i)
        {
            const double f = i < 32 ? 20.0 * std::pow (1000.0, (double) i / 31.0)
                           : i < 39 ? an.fn * std::pow (around[i - 32], 1.0 / std::sqrt (qn))
                                    : fz * std::pow (around[i - 39], 1.0 / std::sqrt (std::max (1.0, std::min (qz, 30.0))));
            if (f >= fs * 0.5) { if (i < 32) i = 31; continue; }
            const double r = std::abs (sectionAnalog (an, f)) + floor;
            const double w = prewarp (f, fs);
            const std::complex<double> sj (0.0, w / dg.g);
            const auto h = dg.firstOrder ? dg.m0 + dg.m2 / (1.0 + sj) : dg.m0 + (dg.m1 * sj + dg.m2) / (sj * sj + dg.k * sj + 1.0);
            e = std::max (e, std::abs (20.0 * std::log10 ((std::abs (h) + floor) / r)));
        }
        return std::isfinite (e) ? e : 1.0e9;
    }

    // choisit la meilleure façon d'apparier chaque section ; kinds (facultatif) : façon imposée (>= 0) ou retour du choix
    inline void toMatched (Design& d, double fs, int* kinds = nullptr, bool reuse = false)
    {
        for (int i = 0; i < d.n; ++i)
        {
            const Section an = d.s[i];
            if (reuse && kinds != nullptr && kinds[i] >= 0)
            {
                Section t = an;
                if (matchAs (t, fs, kinds[i])) { d.s[i] = t; continue; }
            }
            Section best = an; best.g = prewarp (an.fn, fs);
            double be = sectionError (an, best, fs); int bk = mkBilinear;
            for (int k = 1; k < mkNumKinds; ++k)
            {
                if (! kindApplies (an, k)) continue;
                Section t = an;
                if (! matchAs (t, fs, k)) continue;
                const double e = sectionError (an, t, fs);
                if (e < be) { be = e; best = t; bk = k; }
            }
            d.s[i] = best;
            if (kinds != nullptr) kinds[i] = bk;
        }
    }

    // conception numérique complète selon le mode (en phase linéaire : sections appariées, pour l'affichage d'appoint)
    // Droite inclinée en numérique : un plateau d'ordre 1 par octave de tan (pi f / fs). Tout en haut, la hauteur
    // des six derniers est ajustée pour que la droite reste droite jusqu'au bord du spectre.
    inline void digitalFlatTilt (Design& d, double hz, double db, double fs)
    {
        static const double W[6] = { 0.20218, 0.10372, 0.77753, 1.01374, 0.99852, 1.00004 };
        d.n = 0;
        const double step = db / 5.0;
        const int N = std::min (kMaxSections, 1 + (int) std::ceil (std::log2 (4.0 * fs / (kPi * 5.0))));    // jusque sous 5 Hz
        const double low = 4.0 * std::pow (2.0, 1 - N);
        const double c = std::pow (10.0, step * (std::log2 (low * fs / (kPi * hz)) - 0.5) / 20.0);
        for (int i = 0; i < N; ++i)
        {
            const double h = std::pow (10.0, step * (i < 6 ? W[i] : 1.0) / 20.0), wp = 4.0 * std::pow (2.0, -i) * std::sqrt (h);
            auto& s = d.s[d.n++]; s.firstOrder = true; s.fn = std::atan (wp) * fs / kPi; s.g = wp; s.k = 1.0;
            const double sc = i == N - 1 ? c : 1.0;
            s.m0 = sc * h; s.m1 = 0.0; s.m2 = sc * (1.0 - h);
        }
    }

    inline Design design (int type, double hz, double db, double q, double slopeDb, double fs, int mode = zeroLatency, int* kinds = nullptr, bool reuse = false, int flavour = flavourClean)
    {
        if (mode == analog) q = flavourQ (flavour, type, q, db);
        if (type == flatTilt)
        {
            Design t; digitalFlatTilt (t, hz, db, fs);
            if (kinds != nullptr) for (int i = 0; i < t.n; ++i) kinds[i] = mkBilinear;
            return t;
        }
        auto d = designAnalog (type, hz, db, q, slopeDb);
        if (mode == zeroLatency) toBilinear (d, fs); else toMatched (d, fs, kinds, reuse);
        return d;
    }

    // Réponse complexe d'une conception numérique à la fréquence hz (identique au moteur audio)
    inline std::complex<double> response (const Design& d, double hz, double fs)
    {
        const double w = prewarp (hz, fs);
        std::complex<double> h (1.0, 0.0);
        for (int i = 0; i < d.n; ++i)
        {
            const auto& s = d.s[i];
            const std::complex<double> sj (0.0, w / s.g);
            if (s.firstOrder) h *= s.m0 + s.m2 / (1.0 + sj);
            else              h *= s.m0 + (s.m1 * sj + s.m2) / (sj * sj + s.k * sj + 1.0);
        }
        return h;
    }

    inline double responseDb (const Design& d, double hz, double fs)
    {
        return 20.0 * std::log10 (std::max (1.0e-12, std::abs (response (d, hz, fs))));
    }
    inline double analogDb (const Design& d, double hz) { return 10.0 * std::log10 (std::max (1.0e-24, analogMag2 (d, hz))); }

    //------------------------------------------------------------------ état audio d'une section (par canal)
    struct SvfState
    {
        double ic1 = 0.0, ic2 = 0.0;
        void reset() { ic1 = ic2 = 0.0; }
    };

    struct SectionCoeffs
    {
        bool firstOrder = false;
        double a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, G = 0, g = 0, k = 1;
        void from (const Section& s)
        {
            firstOrder = s.firstOrder; m0 = s.m0; m1 = s.m1; m2 = s.m2; g = s.g; k = s.k;
            if (firstOrder) { G = s.g / (1.0 + s.g); return; }
            a1 = 1.0 / (1.0 + s.g * (s.g + s.k)); a2 = s.g * a1; a3 = s.g * a2;
        }
        inline double tick (double x, SvfState& st) const noexcept
        {
            if (firstOrder)
            {
                const double v = (x - st.ic1) * G;
                const double lp = v + st.ic1;
                st.ic1 = lp + v;
                return m0 * x + m2 * lp;
            }
            const double v3 = x - st.ic2;
            const double v1 = a1 * st.ic1 + a2 * v3;
            const double v2 = st.ic2 + a2 * st.ic1 + a3 * v3;
            st.ic1 = 2.0 * v1 - st.ic1;
            st.ic2 = 2.0 * v2 - st.ic2;
            return m0 * x + m1 * v1 + m2 * v2;
        }
    };
}
