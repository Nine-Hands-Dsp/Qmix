#pragma once
#include <algorithm>
#include <cmath>
#include "EqMath.h"

//==============================================================================
//  Bandes dynamiques de QMix : détecteur et temps
//
//  - le détecteur écoute l'entrée du plugin (jamais le son déjà corrigé par les autres bandes) ;
//  - un filtre accordé sur la bande isole ce qu'elle voit : passe-bande (cloche, tilt), passe-bas (Low Shelf), passe-haut (High Shelf) ;
//  - chaque échantillon donne un dépassement en dB (seuil, genou), tenu un court instant, puis lissé :
//    attaque, retour en deux étages (un réservoir lent rend le retour plus long après un son tenu) ;
//  - Dynamics Auto : le seuil suit le niveau de crête de la bande (retour très lent).
//==============================================================================
namespace qmix
{
    // interpolation monotone (Fritsch-Carlson), plate en dehors de la table
    inline double monoInterp (const double* x, const double* y, int n, double v)
    {
        if (v <= x[0]) return y[0];
        if (v >= x[n - 1]) return y[n - 1];
        int i = 0; while (v > x[i + 1]) ++i;
        auto sl = [&] (int j) { return (y[j + 1] - y[j]) / (x[j + 1] - x[j]); };
        auto tg = [&] (int j)
        {
            if (j == 0) return sl (0);
            if (j == n - 1) return sl (n - 2);
            const double a = sl (j - 1), b = sl (j);
            if (a * b <= 0.0) return 0.0;
            const double h0 = x[j] - x[j - 1], h1 = x[j + 1] - x[j], w1 = 2 * h1 + h0, w2 = h1 + 2 * h0;
            return (w1 + w2) / (w1 / a + w2 / b);
        };
        const double h = x[i + 1] - x[i], t = (v - x[i]) / h, t2 = t * t, t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * y[i] + (t3 - 2 * t2 + t) * h * tg (i) + (3 * t2 - 2 * t3) * y[i + 1] + (t3 - t2) * h * tg (i + 1);
    }

    // étendue d'une bande (Hz), bornée au spectre utile : d'elle dépendent tous les temps et le genou
    struct DynSpan { double low, high, octaves, centre; };
    inline DynSpan dynSpan (int type, double hz, double q)
    {
        DynSpan s;
        if (type == lowShelf)       { s.low = 20.0; s.high = std::max (20.0, hz); }
        else if (type == highShelf) { s.low = std::min (30000.0, hz); s.high = 30000.0; }
        else
        {
            q = std::clamp (q, 0.025, 40.0);
            if (type == tiltShelf || type == flatTilt) q = 2.0 * std::pow (q, kShelfQExp);           // tilt : largeur de la bascule
            const double half = std::exp (std::asinh (1.41421356237 / q));
            s.low = std::max (10.0, hz / half); s.high = std::min (30000.0, hz * half);
            if (s.high < s.low) s.high = s.low;
        }
        s.octaves = std::log2 (s.high / s.low);
        s.centre = std::sqrt (s.low * s.high);
        return s;
    }

    // constantes de temps en millisecondes : attaque, tenue, remplissage et vidange du réservoir lent, retour
    struct DynTimes { double attack = 3.38, hold = 9.28, fill = 57.2, slow = 242.9, release = 49.4; };

    inline DynTimes dynTimes (int type, double hz, double q, double attack01, double release01)
    {
        const auto s = dynSpan (type, hz, q);
        const double a = std::clamp (attack01, 0.0, 1.0), r = std::clamp (release01, 0.0, 1.0);
        const double wide = std::clamp ((s.octaves - 2.0) / 6.0, 0.0, 1.0), deep = std::min (1.0, 100.0 / s.centre);   // bande large ; bande grave
        // attaque la plus longue, selon le bord grave de la bande
        const double x = std::log (std::clamp (s.low, 10.0, 20000.0) / 1000.0);
        const double longest = std::min (245.65, std::exp (4.08939661 + x * (-0.279407158 + x * (0.0343797801 + x * 0.00253873621))));
        const double att = 0.25 + longest * a * a * a * a;
        // retour, relatif à la position 50 %
        static const double rx[5] = { 0.0, 0.125, 0.25, 0.375, 0.5 }, ry[5] = { 0.02088, 0.0391, 0.2917, 0.599, 1.0 };
        const double rel = r <= 0.5 ? monoInterp (rx, ry, 5, r) : r <= 0.71464 ? 1.0 + 3.208 * (r - 0.5) : 3.7711 - 7.298 * (1.0 - r);
        constexpr double k = 0.43429448190325;                                                       // 1 / ln 10 : durées données pour 90 % du trajet
        DynTimes t;
        t.attack  = k * (att + 10.0 * wide);
        t.hold    = k * (15.0 + 20.0 * std::min (1.0, wide + deep));
        t.fill    = k * std::max (120.0, 300.0 - 30.0 * att);
        t.slow    = k * (250.0 + 309.2 * rel);
        t.release = k * (107.787 + 59.886 * deep) * rel;
        return t;
    }

    // demi-genou (dB) selon la plage et la largeur de la bande
    inline double dynKnee (int type, double hz, double range, double q)
    {
        const double r = std::min (30.0, std::abs (range)) / 30.0;
        return 1.5 + 21.0 * r * r + 1.5 * std::clamp (dynSpan (type, hz, q).octaves - 3.0, 0.0, 5.0);
    }

    struct DynSettings
    {
        SectionCoeffs filter;
        bool autoThresh = true;
        double range = 0.0, knee = 14.0, thresh = -20.0;                              // dB, plage en valeur absolue
        double cA = 1, cH = 1, cF = 1, cS = 1, cR = 1, cM = 1;                        // coefficients par échantillon

        void setFilter (int type, double hz, double q, double fs)
        {
            Section s;
            s.fn = hz; s.g = prewarp (hz, fs);
            s.k = 1.41421356237 / std::min (1.5 * q, 10.0);
            if (type != lowShelf && type != highShelf)                                 // largeur exacte jusqu'en haut du spectre
            {
                const double w = kPi * std::min (hz, 0.49 * fs) / fs;
                s.k *= std::tan (w) / w;
            }
            if (type == lowShelf)       { s.m0 = 0; s.m1 = 0; s.m2 = 1; }
            else if (type == highShelf) { s.m0 = 1; s.m1 = -s.k; s.m2 = -1; }
            else                        { s.m0 = 0; s.m1 = s.k; s.m2 = 0; }
            filter.from (s);
        }
        void setTimes (const DynTimes& t, double fs)
        {
            auto c = [fs] (double ms) { return 1.0 - std::exp (-1000.0 / (ms * fs)); };
            cA = c (t.attack); cH = c (t.hold); cF = c (t.fill); cS = c (t.slow); cR = c (t.release); cM = c (4369.0);
        }
    };

    // état audio du détecteur d'une bande : donne le gain dynamique (dB, toujours positif) échantillon par échantillon
    struct DynDetector
    {
        SvfState st[2];
        double hold = 0.0, slow = 0.0, out = 0.0, peak = 0.0;
        void reset() { st[0].reset(); st[1].reset(); hold = slow = out = peak = 0.0; }
        void resetFilter() { st[0].reset(); st[1].reset(); }

        void process (const double* a, const double* b, int n, const DynSettings& s, double* g) noexcept
        {
            constexpr double kDb = 8.685889638065035;                                  // 20 / ln 10
            const double R = s.range, h = s.knee, inv4h = 0.25 / h;
            const double ref0 = s.autoThresh ? 1.0 : std::exp (s.thresh / kDb);
            const double base = s.autoThresh ? R : 0.0;                                // Auto : le seuil est R sous la crête suivie
            const double gate = std::exp (-(h + base) / kDb);
            double e = hold, z = slow, y = out, m = peak;
            for (int i = 0; i < n; ++i)
            {
                double u = std::abs (s.filter.tick (a[i], st[0]));
                if (b != nullptr) u = std::max (u, std::abs (s.filter.tick (b[i], st[1])));
                double ref = ref0;
                if (s.autoThresh) { if (u > m) m = u; else m += (u - m) * s.cM; ref = std::max (m, 0.01); }
                double c = 0.0;
                if (u > ref * gate)
                {
                    const double o = kDb * std::log (u / ref) + base;
                    c = o >= h ? o : o <= -h ? 0.0 : (o + h) * (o + h) * inv4h;
                    if (c > R) c = R;
                }
                if (c > e) e = c; else e += (c - e) * s.cH;
                z += (e - z) * (e > z ? s.cF : s.cS);
                const double goal = std::max (e, z);
                y += (goal - y) * (goal > y ? s.cA : s.cR);
                g[i] = y;
            }
            if (! (std::isfinite (y) && std::isfinite (z) && std::isfinite (m))) { reset(); std::fill (g, g + n, 0.0); return; }
            hold = e; slow = z; out = y; peak = s.autoThresh ? m : 0.0;
        }
    };
}
