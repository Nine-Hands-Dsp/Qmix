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

    // temps en millisecondes : attaque, tenue, remplissage et vidange du réservoir lent, retour
    struct DynTimes { double attack = 3.37, hold = 9.35, fill = 57.25, slow = 242.9, release = 49.45; };

    inline DynTimes dynTimes (int type, double hz, double q, double attack01, double release01)
    {
        // à 50 % d'attaque et de retour, cloche de Q 1, selon la fréquence
        static const double lf[6]  = { std::log (50.0), std::log (100.0), std::log (300.0), std::log (1000.0), std::log (5000.0), std::log (12000.0) };
        static const double tA[6]  = { 7.71, 6.81, 4.70, 3.375, 2.49, 1.88 }, tH[6] = { 15.3, 15.2, 11.33, 9.33, 8.55, 7.95 }, tR[6] = { 72.8, 72.8, 55.5, 49.45, 47.4, 47.3 };
        // selon le Q (à 1 kHz)
        static const double lq[4]  = { std::log (0.3), 0.0, std::log (4.0), std::log (12.0) };
        static const double qA[4]  = { 6.892, 3.375, 1.892, 1.788 }, qH[4] = { 13.6, 9.33, 7.41, 7.41 };
        // remplissage du réservoir, selon le bord grave de la bande
        static const double le[7]  = { std::log (180.0), std::log (518.0), std::log (839.0), std::log (943.0), std::log (1000.0), std::log (2588.0), std::log (6200.0) };
        static const double tF[7]  = { 52.12, 57.25, 73.3, 76.8, 78.4, 84.0, 91.0 };
        static const double px[5]  = { 0.0, 0.25, 0.5, 0.75, 1.0 }, fillAtt[5] = { 5.87, 4.91, 0.0, -4.4, -4.4 };
        static const double phi[5] = { 0.0, 0.0727, 0.2615, 0.515, 1.0 };

        const double x = std::log (std::clamp (hz, 10.0, 30000.0)), lqv = std::log (std::clamp (q, 0.025, 40.0));
        const double a = std::clamp (attack01, 0.0, 1.0), r = std::clamp (release01, 0.0, 1.0);
        DynTimes t;
        t.attack  = monoInterp (lf, tA, 6, x);
        t.hold    = monoInterp (lf, tH, 6, x);
        t.release = monoInterp (lf, tR, 6, x);
        double edge = x;
        if (type == lowShelf)       { t.attack *= 9.414 / 3.375; t.hold *= 15.2 / 9.33; t.release *= 65.2 / 49.45; edge = 0.0; }
        else if (type == highShelf) { t.attack *= 3.833 / 3.375; t.hold *= 10.8 / 9.33; t.release *= 47.35 / 49.45; }
        else
        {
            const bool tilt = type == tiltShelf || type == flatTilt;              // tilt : temps d'une cloche trois fois plus étroite
            const double lqt = lqv + (tilt ? std::log (3.0) : 0.0);
            t.attack *= monoInterp (lq, qA, 4, lqt) / 3.375;
            t.hold   *= monoInterp (lq, qH, 4, lqt) / 9.33;
            const double w = 0.70710678 / (std::clamp (q, 0.025, 40.0) * (tilt ? 1.87 : 1.0));   // demi-largeur de la bande
            edge = x + std::log (std::sqrt (1.0 + w * w) - w);
        }
        t.attack = std::clamp (t.attack, 1.2, 10.0);
        t.hold = std::clamp (t.hold, 7.4, 15.3);
        t.release = std::clamp (t.release, 47.3, 72.8);
        const double fill50 = monoInterp (le, tF, 7, edge);
        {
            const double s = std::clamp ((fill50 - 52.1) / 78.0, 1.0e-4, 0.9999), l = std::log (s / (1.0 - s)) + monoInterp (px, fillAtt, 5, a);
            t.fill = 52.1 + 78.0 / (1.0 + std::exp (-l));
        }
        t.attack *= (1.05 + 37.17 * a * a * a * a) / 3.373;
        const double ph = monoInterp (px, phi, 5, r);
        t.slow = 110.5 + 503.0 * ph;
        t.release *= (1.1 + 185.6 * ph) / 49.63;
        return t;
    }

    // demi-genou (dB) selon la plage, le Q et la forme
    inline double dynKnee (int type, double range, double q)
    {
        const double r = std::min (30.0, std::abs (range)) / 30.0;
        if (type == tiltShelf || type == flatTilt) q *= 3.0;
        const double shape = type == lowShelf ? 3.99 : type == highShelf ? 2.87 : 0.4726 / (std::max (0.2, q) * std::max (0.2, q));
        return 1.5 + 21.0 * r * r + shape;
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
                if (e > y) y += (e - y) * s.cA; else y += (std::max (e, z) - y) * s.cR;
                g[i] = y;
            }
            if (! (std::isfinite (y) && std::isfinite (z) && std::isfinite (m))) { reset(); std::fill (g, g + n, 0.0); return; }
            hold = e; slow = z; out = y; peak = s.autoThresh ? m : 0.0;
        }
    };
}
