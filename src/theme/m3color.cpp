#include "m3color.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace nest::theme {

namespace {

constexpr double kPi = 3.14159265358979323846;

double pyRound(double v) {
    return std::nearbyint(v);
}

int clampInt(int lo, int hi, int v) {
    return v < lo ? lo : (v > hi ? hi : v);
}

double clampDouble(double lo, double hi, double v) {
    return v < lo ? lo : (v > hi ? hi : v);
}

int signum(double v) {
    return v < 0.0 ? -1 : (v == 0.0 ? 0 : 1);
}

double lerp(double start, double stop, double amount) {
    return (1.0 - amount) * start + amount * stop;
}

int sanitizeDegreesInt(int deg) {
    deg = deg % 360;
    if (deg < 0)
        deg += 360;
    return deg;
}

double sanitizeDegreesDouble(double deg) {
    deg = std::fmod(deg, 360.0);
    if (deg < 0.0)
        deg += 360.0;
    return deg;
}

std::array<double, 3> matrixMultiply(const std::array<double, 3>& row, const std::array<std::array<double, 3>, 3>& m) {
    return {
        row[0] * m[0][0] + row[1] * m[0][1] + row[2] * m[0][2],
        row[0] * m[1][0] + row[1] * m[1][1] + row[2] * m[1][2],
        row[0] * m[2][0] + row[1] * m[2][1] + row[2] * m[2][2],
    };
}

constexpr std::array<std::array<double, 3>, 3> kSrgbToXyz = {{
    {{ 0.41233895, 0.35762064, 0.18051042 }},
    {{ 0.2126, 0.7152, 0.0722 }},
    {{ 0.01932141, 0.11916382, 0.95034478 }},
}};

constexpr std::array<std::array<double, 3>, 3> kXyzToSrgb = {{
    {{ 3.2413774792388685, -1.5376652402851851, -0.49885366846268053 }},
    {{ -0.9691452513005321, 1.8758853451067872, 0.04156585616912061 }},
    {{ 0.05562093689691305, -0.20395524564742123, 1.0571799111220335 }},
}};

constexpr std::array<double, 3> kWhitePointD65 = { 95.047, 100.0, 108.883 };

uint32_t argbFromRgb(int r, int g, int b) {
    return (0xFFu << 24) | (static_cast<uint32_t>(r & 255) << 16) | (static_cast<uint32_t>(g & 255) << 8) |
           static_cast<uint32_t>(b & 255);
}

int redFromArgb(uint32_t argb) { return static_cast<int>((argb >> 16) & 255u); }
int greenFromArgb(uint32_t argb) { return static_cast<int>((argb >> 8) & 255u); }
int blueFromArgb(uint32_t argb) { return static_cast<int>(argb & 255u); }

double linearized(int rgbComponent) {
    const double n = static_cast<double>(rgbComponent) / 255.0;
    if (n <= 0.040449936)
        return n / 12.92 * 100.0;
    return std::pow((n + 0.055) / 1.055, 2.4) * 100.0;
}

int delinearized(double rgbComponent) {
    const double n = rgbComponent / 100.0;
    double d = 0.0;
    if (n <= 0.0031308)
        d = n * 12.92;
    else
        d = 1.055 * std::pow(n, 1.0 / 2.4) - 0.055;
    return clampInt(0, 255, static_cast<int>(std::llround(d * 255.0)));
}

uint32_t argbFromLinrgb(const std::array<double, 3>& linrgb) {
    return argbFromRgb(delinearized(linrgb[0]), delinearized(linrgb[1]), delinearized(linrgb[2]));
}

uint32_t argbFromXyz(double x, double y, double z) {
    const double lr = kXyzToSrgb[0][0] * x + kXyzToSrgb[0][1] * y + kXyzToSrgb[0][2] * z;
    const double lg = kXyzToSrgb[1][0] * x + kXyzToSrgb[1][1] * y + kXyzToSrgb[1][2] * z;
    const double lb = kXyzToSrgb[2][0] * x + kXyzToSrgb[2][1] * y + kXyzToSrgb[2][2] * z;
    return argbFromRgb(delinearized(lr), delinearized(lg), delinearized(lb));
}

std::array<double, 3> xyzFromArgb(uint32_t argb) {
    return matrixMultiply({ linearized(redFromArgb(argb)), linearized(greenFromArgb(argb)), linearized(blueFromArgb(argb)) },
        kSrgbToXyz);
}

double labF(double t) {
    constexpr double e = 216.0 / 24389.0;
    constexpr double kappa = 24389.0 / 27.0;
    return (t > e) ? std::cbrt(t) : (kappa * t + 16.0) / 116.0;
}

double labInvf(double ft) {
    constexpr double e = 216.0 / 24389.0;
    constexpr double kappa = 24389.0 / 27.0;
    const double ft3 = ft * ft * ft;
    return (ft3 > e) ? ft3 : (116.0 * ft - 16.0) / kappa;
}

std::array<double, 3> labFromArgb(uint32_t argb) {
    const double lr = linearized(redFromArgb(argb));
    const double lg = linearized(greenFromArgb(argb));
    const double lb = linearized(blueFromArgb(argb));
    const double x = kSrgbToXyz[0][0] * lr + kSrgbToXyz[0][1] * lg + kSrgbToXyz[0][2] * lb;
    const double y = kSrgbToXyz[1][0] * lr + kSrgbToXyz[1][1] * lg + kSrgbToXyz[1][2] * lb;
    const double z = kSrgbToXyz[2][0] * lr + kSrgbToXyz[2][1] * lg + kSrgbToXyz[2][2] * lb;
    const double fx = labF(x / kWhitePointD65[0]);
    const double fy = labF(y / kWhitePointD65[1]);
    const double fz = labF(z / kWhitePointD65[2]);
    return { 116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz) };
}

double yFromLstar(double lstar) {
    return 100.0 * labInvf((lstar + 16.0) / 116.0);
}

double lstarFromY(double y) {
    return labF(y / 100.0) * 116.0 - 16.0;
}

double lstarFromArgb(uint32_t argb) {
    return lstarFromY(xyzFromArgb(argb)[1]);
}

uint32_t argbFromLstar(double lstar) {
    const int c = delinearized(yFromLstar(lstar));
    return argbFromRgb(c, c, c);
}

struct ViewingConditions {
    double n = 0.0;
    double aw = 0.0;
    double nbb = 0.0;
    double ncb = 0.0;
    double c = 0.0;
    double nc = 0.0;
    std::array<double, 3> rgbD{};
    double fl = 0.0;
    double flRoot = 0.0;
    double z = 0.0;

    static ViewingConditions makeDefault() {
        const auto& wp = kWhitePointD65;
        const double adaptingLum = (200.0 / kPi) * yFromLstar(50.0) / 100.0;
        const double bgLstar = 50.0;
        const double surround = 2.0;
        const double rw = wp[0] * 0.401288 + wp[1] * 0.650173 + wp[2] * -0.051461;
        const double gw = wp[0] * -0.250268 + wp[1] * 1.204414 + wp[2] * 0.045854;
        const double bw = wp[0] * -0.002079 + wp[1] * 0.048952 + wp[2] * 0.953127;
        const double f = 0.8 + surround / 10.0;
        const double cv = (f >= 0.9) ? lerp(0.59, 0.69, (f - 0.9) * 10.0) : lerp(0.525, 0.59, (f - 0.8) * 10.0);
        double d = f * (1.0 - (1.0 / 3.6) * std::exp((-adaptingLum - 42.0) / 92.0));
        d = std::clamp(d, 0.0, 1.0);
        const std::array<double, 3> rgbD = {
            d * (100.0 / rw) + 1.0 - d,
            d * (100.0 / gw) + 1.0 - d,
            d * (100.0 / bw) + 1.0 - d,
        };
        const double k = 1.0 / (5.0 * adaptingLum + 1.0);
        const double k4 = k * k * k * k;
        const double k4f = 1.0 - k4;
        const double fl = k4 * adaptingLum + 0.1 * k4f * k4f * std::cbrt(5.0 * adaptingLum);
        const double n = yFromLstar(bgLstar) / wp[1];
        const double z = 1.48 + std::sqrt(n);
        const double nbb = 0.725 / std::pow(n, 0.2);
        const double ncb = nbb;
        const std::array<double, 3> af = {
            std::pow((fl * rgbD[0] * rw) / 100.0, 0.42),
            std::pow((fl * rgbD[1] * gw) / 100.0, 0.42),
            std::pow((fl * rgbD[2] * bw) / 100.0, 0.42),
        };
        const std::array<double, 3> a = {
            (400.0 * af[0]) / (af[0] + 27.13),
            (400.0 * af[1]) / (af[1] + 27.13),
            (400.0 * af[2]) / (af[2] + 27.13),
        };
        const double aw = (2.0 * a[0] + a[1] + 0.05 * a[2]) * nbb;
        return { n, aw, nbb, ncb, cv, f, rgbD, fl, std::pow(fl, 0.25), z };
    }

    static const ViewingConditions& defaultVc() {
        static const ViewingConditions vc = makeDefault();
        return vc;
    }
};

struct Cam16 {
    double hue = 0.0;
    double chroma = 0.0;
    double j = 0.0;

    static Cam16 fromInt(uint32_t argb) {
        const auto& vc = ViewingConditions::defaultVc();
        const double rl = linearized(redFromArgb(argb));
        const double gl = linearized(greenFromArgb(argb));
        const double bl = linearized(blueFromArgb(argb));
        const double x = 0.41233895 * rl + 0.35762064 * gl + 0.18051042 * bl;
        const double y = 0.2126 * rl + 0.7152 * gl + 0.0722 * bl;
        const double z = 0.01932141 * rl + 0.11916382 * gl + 0.95034478 * bl;

        const double rc = 0.401288 * x + 0.650173 * y - 0.051461 * z;
        const double gc = -0.250268 * x + 1.204414 * y + 0.045854 * z;
        const double bc = -0.002079 * x + 0.048952 * y + 0.953127 * z;

        const double rd = vc.rgbD[0] * rc;
        const double gd = vc.rgbD[1] * gc;
        const double bd = vc.rgbD[2] * bc;

        const double raf = std::pow((vc.fl * std::abs(rd)) / 100.0, 0.42);
        const double gaf = std::pow((vc.fl * std::abs(gd)) / 100.0, 0.42);
        const double baf = std::pow((vc.fl * std::abs(bd)) / 100.0, 0.42);

        const double ra = (signum(rd) * 400.0 * raf) / (raf + 27.13);
        const double ga = (signum(gd) * 400.0 * gaf) / (gaf + 27.13);
        const double ba = (signum(bd) * 400.0 * baf) / (baf + 27.13);

        const double a = (11.0 * ra - 12.0 * ga + ba) / 11.0;
        const double b = (ra + ga - 2.0 * ba) / 9.0;
        const double u = (20.0 * ra + 20.0 * ga + 21.0 * ba) / 20.0;
        const double p2 = (40.0 * ra + 20.0 * ga + ba) / 20.0;
        const double hue = sanitizeDegreesDouble(std::atan2(b, a) * 180.0 / kPi);
        const double ac = p2 * vc.nbb;
        const double j = 100.0 * std::pow(ac / vc.aw, vc.c * vc.z);
        const double huePrime = (hue < 20.14) ? (hue + 360.0) : hue;
        const double eHue = 0.25 * (std::cos((huePrime * kPi) / 180.0 + 2.0) + 3.8);
        const double p1 = (50000.0 / 13.0) * eHue * vc.nc * vc.ncb;
        const double t = (p1 * std::sqrt(a * a + b * b)) / (u + 0.305);
        const double alpha = std::pow(t, 0.9) * std::pow(1.64 - std::pow(0.29, vc.n), 0.73);
        const double chroma = alpha * std::sqrt(j / 100.0);
        return { hue, chroma, j };
    }
};

struct HctSolver {
    static constexpr std::array<std::array<double, 3>, 3> kScaledDiscountFromLinrgb = {{
        {{ 0.001200833568784504, 0.002389694492170889, 0.0002795742885861124 }},
        {{ 0.0005891086651375999, 0.0029785502573438758, 0.0003270666104008398 }},
        {{ 0.00010146692491640572, 0.0005364214359186694, 0.0032979401770712076 }},
    }};

    static constexpr std::array<std::array<double, 3>, 3> kLinrgbFromScaledDiscount = {{
        {{ 1373.2198709594231, -1100.4251190754821, -7.278681089101213 }},
        {{ -271.815969077903, 559.6580465940733, -32.46047482791194 }},
        {{ 1.9622899599665666, -57.173814538844006, 308.7233197812385 }},
    }};

    static constexpr std::array<double, 3> kYFromLinrgb = { 0.2126, 0.7152, 0.0722 };

    static const std::array<double, 256>& criticalPlanes() {
        static const std::array<double, 256> kPlanes = {
            0.015176349177441876, 0.045529047532325624, 0.07588174588720938, 0.10623444424209313,
            0.13658714259697685, 0.16693984095186062, 0.19729253930674434, 0.2276452376616281,
            0.2579979360165119, 0.28835063437139563, 0.3188300904430532, 0.350925934958123,
            0.3848314933096426, 0.42057480301049466, 0.458183274052838, 0.4976837250274023,
            0.5391024159806381, 0.5824650784040898, 0.6277969426914107, 0.6751227633498623,
            0.7244668422128921, 0.775853049866786, 0.829304845476233, 0.8848452951698498,
            0.942497089126609, 1.0022825574869039, 1.0642236851973577, 1.1283421258858297,
            1.1946592148522128, 1.2631959812511864, 1.3339731595349034, 1.407011200216447,
            1.4823302800086415, 1.5599503113873272, 1.6398909516233677, 1.7221716113234105,
            1.8068114625156377, 1.8938294463134073, 1.9832442801866852, 2.075074464868551,
            2.1693382909216234, 2.2660538449872063, 2.36523901573795, 2.4669114995532007,
            2.5710888059345764, 2.6777882626779785, 2.7870270208169257, 2.898822059350997,
            3.0131901897720907, 3.1301480604002863, 3.2497121605402226, 3.3718988244681087,
            3.4967242352587946, 3.624204428461639, 3.754355295633311, 3.887192587735158,
            4.022731918402185, 4.160988767090289, 4.301978482107941, 4.445716283538092,
            4.592217266055746, 4.741496401646282, 4.893568542229298, 5.048448422192488,
            5.20615066083972, 5.3666897647573375, 5.5300801301023865, 5.696336044816294,
            5.865471690767354, 6.037501145825082, 6.212438385869475, 6.390297286737924,
            6.571091626112461, 6.7548350853498045, 6.941541251256611, 7.131223617812143,
            7.323895587840543, 7.5195704746346665, 7.7182615035334345, 7.919981813454504,
            8.124744458384042, 8.332562408825165, 8.543448553206703, 8.757415699253682,
            8.974476575321063, 9.194643831691977, 9.417930041841839, 9.644347703669503,
            9.873909240696694, 10.106627003236781, 10.342513269534024, 10.58158024687427,
            10.8238400726681, 11.069304815507364, 11.317986476196008, 11.569896988756009,
            11.825048221409341, 12.083451977536606, 12.345119996613247, 12.610063955123938,
            12.878295467455942, 13.149826086772048, 13.42466730586372, 13.702830557985108,
            13.984327217668513, 14.269168601521828, 14.55736596900856, 14.848930523210871,
            15.143873411576273, 15.44220572664832, 15.743938506781891, 16.04908273684337,
            16.35764934889634, 16.66964922287304, 16.985093187232053, 17.30399201960269,
            17.62635644741625, 17.95219714852476, 18.281524751807332, 18.614349837764564,
            18.95068293910138, 19.290534541298456, 19.633915083172692, 19.98083495742689,
            20.331304511189067, 20.685334046541502, 21.042933821039977, 21.404114048223256,
            21.76888489811322, 22.137256497705877, 22.50923893145328, 22.884842241736916,
            23.264076429332462, 23.6469514538663, 24.033477234264016, 24.42366364919083,
            24.817520537484558, 25.21505769858089, 25.61628489293138, 26.021211842414342,
            26.429848230738664, 26.842203703840827, 27.258287870275353, 27.678110301598522,
            28.10168053274597, 28.529008062403893, 28.96010235337422, 29.39497283293396,
            29.83362889318845, 30.276079891419332, 30.722335150426627, 31.172403958865512,
            31.62629557157785, 32.08401920991837, 32.54558406207592, 33.010999283389665,
            33.4802739966603, 33.953417292456834, 34.430438229418264, 34.911345834551085,
            35.39614910352207, 35.88485700094671, 36.37747846067349, 36.87402238606382,
            37.37449765026789, 37.87891309649659, 38.38727753828926, 38.89959975977785,
            39.41588851594697, 39.93615253289054, 40.460400508064545, 40.98864111053629,
            41.520882981230194, 42.05713473317016, 42.597404951718396, 43.141702194811224,
            43.6900349931913, 44.24241185063697, 44.798841244188324, 45.35933162437017,
            45.92389141541209, 46.49252901546552, 47.065252796817916, 47.64207110610409,
            48.22299226451468, 48.808024568002054, 49.3971762874833, 49.9904556690408,
            50.587870934119984, 51.189430279724725, 51.79514187861014, 52.40501387947288,
            53.0190544071392, 53.637271562750364, 54.259673423945976, 54.88626804504493,
            55.517063457223934, 56.15206766869424, 56.79128866487574, 57.43473440856916,
            58.08241284012621, 58.734331877617365, 59.39049941699807, 60.05092333227251,
            60.715611475655585, 61.38457167773311, 62.057811747619894, 62.7353394731159,
            63.417162620860914, 64.10328893648692, 64.79372614476921, 65.48848194977529,
            66.18756403501224, 66.89098006357258, 67.59873767827808, 68.31084450182222,
            69.02730813691093, 69.74813616640164, 70.47333615344107, 71.20291564160104,
            71.93688215501312, 72.67524319850172, 73.41800625771542, 74.16517879925733,
            74.9167682708136, 75.67278210128072, 76.43322770089146, 77.1981124613393,
            77.96744375590167, 78.74122893956174, 79.51947534912904, 80.30219030335869,
            81.08938110306934, 81.88105503125999, 82.67721935322541, 83.4778813166706,
            84.28304815182372, 85.09272707154808, 85.90692527145302, 86.72564993000343,
            87.54890820862819, 88.3767072518277, 89.2090541872801, 90.04595612594655,
            90.88742016217518, 91.73345337380438, 92.58406282226491, 93.43925555268066,
            94.29903859396902, 95.16341895893969, 96.03240364439274, 96.9059996312159,
            97.78421388448044, 98.6670533535366, 99.55452497210776, 100.0
        };
        return kPlanes;
    }

    static double sanitizeRadians(double a) {
        return std::fmod(a + kPi * 8.0, kPi * 2.0);
    }

    static double trueDelinearized(double rgbComp) {
        const double n = rgbComp / 100.0;
        const double d = (n <= 0.0031308) ? (n * 12.92) : (1.055 * std::pow(n, 1.0 / 2.4) - 0.055);
        return d * 255.0;
    }

    static double chromaticAdaptation(double comp) {
        const double af = std::pow(std::abs(comp), 0.42);
        return signum(comp) * 400.0 * af / (af + 27.13);
    }

    static double inverseChromaticAdaptation(double adapted) {
        const double aa = std::abs(adapted);
        const double base = std::max(0.0, 27.13 * aa / (400.0 - aa));
        return signum(adapted) * std::pow(base, 1.0 / 0.42);
    }

    static double hueOf(const std::array<double, 3>& linrgb) {
        const auto sd = matrixMultiply(linrgb, kScaledDiscountFromLinrgb);
        const double ra = chromaticAdaptation(sd[0]);
        const double ga = chromaticAdaptation(sd[1]);
        const double ba = chromaticAdaptation(sd[2]);
        const double a = (11.0 * ra - 12.0 * ga + ba) / 11.0;
        const double b = (ra + ga - 2.0 * ba) / 9.0;
        return std::atan2(b, a);
    }

    static bool areInCyclicOrder(double a, double b, double c) {
        return sanitizeRadians(b - a) < sanitizeRadians(c - a);
    }

    static std::array<double, 3> setCoordinate(
        const std::array<double, 3>& src, double coord, const std::array<double, 3>& dst, int axis) {
        const double t = (coord - src[axis]) / (dst[axis] - src[axis]);
        return {
            src[0] + (dst[0] - src[0]) * t,
            src[1] + (dst[1] - src[1]) * t,
            src[2] + (dst[2] - src[2]) * t,
        };
    }

    static bool isBounded(double x) { return 0.0 <= x && x <= 100.0; }

    static std::array<double, 3> nthVertex(double y, int n) {
        const double kr = kYFromLinrgb[0];
        const double kg = kYFromLinrgb[1];
        const double kb = kYFromLinrgb[2];
        const double ca = (n % 4 <= 1) ? 0.0 : 100.0;
        const double cb = (n % 2 == 0) ? 0.0 : 100.0;
        if (n < 4) {
            const double r = (y - ca * kg - cb * kb) / kr;
            if (isBounded(r))
                return { r, ca, cb };
        } else if (n < 8) {
            const double g = (y - cb * kr - ca * kb) / kg;
            if (isBounded(g))
                return { cb, g, ca };
        } else {
            const double b = (y - ca * kr - cb * kg) / kb;
            if (isBounded(b))
                return { ca, cb, b };
        }
        return { -1.0, -1.0, -1.0 };
    }

    static std::array<std::array<double, 3>, 2> bisectToSegment(double y, double targetHue) {
        std::array<double, 3> left = { -1.0, -1.0, -1.0 };
        std::array<double, 3> right = left;
        double leftHue = 0.0;
        double rightHue = 0.0;
        bool initialized = false;
        bool uncut = true;

        for (int n = 0; n < 12; ++n) {
            const auto mid = nthVertex(y, n);
            if (mid[0] < 0.0)
                continue;
            const double midHue = hueOf(mid);
            if (!initialized) {
                left = right = mid;
                leftHue = rightHue = midHue;
                initialized = true;
                continue;
            }
            if (uncut || areInCyclicOrder(leftHue, midHue, rightHue)) {
                uncut = false;
                if (areInCyclicOrder(leftHue, targetHue, midHue)) {
                    right = mid;
                    rightHue = midHue;
                } else {
                    left = mid;
                    leftHue = midHue;
                }
            }
        }
        return { left, right };
    }

    static std::array<double, 3> bisectToLimit(double y, double targetHue) {
        const auto seg = bisectToSegment(y, targetHue);
        auto left = seg[0];
        double leftHue = hueOf(left);
        auto right = seg[1];
        const auto& planes = criticalPlanes();

        for (int axis = 0; axis < 3; ++axis) {
            if (left[axis] != right[axis]) {
                int lp = -1;
                int rp = 255;
                if (left[axis] < right[axis]) {
                    lp = static_cast<int>(std::floor(trueDelinearized(left[axis]) - 0.5));
                    rp = static_cast<int>(std::ceil(trueDelinearized(right[axis]) - 0.5));
                } else {
                    lp = static_cast<int>(std::ceil(trueDelinearized(left[axis]) - 0.5));
                    rp = static_cast<int>(std::floor(trueDelinearized(right[axis]) - 0.5));
                }
                for (int i = 0; i < 8; ++i) {
                    if (std::abs(rp - lp) <= 1)
                        break;
                    const int mp = static_cast<int>(std::floor((lp + rp) / 2.0));
                    const double coord = planes[static_cast<size_t>(std::clamp(mp, 0, 255))];
                    const auto mid = setCoordinate(left, coord, right, axis);
                    const double midHue = hueOf(mid);
                    if (areInCyclicOrder(leftHue, targetHue, midHue)) {
                        right = mid;
                        rp = mp;
                    } else {
                        left = mid;
                        leftHue = midHue;
                        lp = mp;
                    }
                }
            }
        }
        return {
            (left[0] + right[0]) / 2.0,
            (left[1] + right[1]) / 2.0,
            (left[2] + right[2]) / 2.0,
        };
    }

    static uint32_t findResultByJ(double hueRadians, double chroma, double y) {
        double j = std::sqrt(y) * 11.0;
        const auto& vc = ViewingConditions::defaultVc();
        const double tInner = 1.0 / std::pow(1.64 - std::pow(0.29, vc.n), 0.73);
        const double eHue = 0.25 * (std::cos(hueRadians + 2.0) + 3.8);
        const double p1 = eHue * (50000.0 / 13.0) * vc.nc * vc.ncb;
        const double hSin = std::sin(hueRadians);
        const double hCos = std::cos(hueRadians);

        for (int iter = 0; iter < 5; ++iter) {
            const double jNorm = j / 100.0;
            const double alpha = (chroma != 0.0 && j != 0.0) ? (chroma / std::sqrt(jNorm)) : 0.0;
            const double t = std::pow(alpha * tInner, 1.0 / 0.9);
            const double ac = vc.aw * std::pow(jNorm, 1.0 / vc.c / vc.z);
            const double p2 = ac / vc.nbb;
            const double gamma = 23.0 * (p2 + 0.305) * t / (23.0 * p1 + 11.0 * t * hCos + 108.0 * t * hSin);
            const double a = gamma * hCos;
            const double b = gamma * hSin;
            const double ra = (460.0 * p2 + 451.0 * a + 288.0 * b) / 1403.0;
            const double ga = (460.0 * p2 - 891.0 * a - 261.0 * b) / 1403.0;
            const double ba = (460.0 * p2 - 220.0 * a - 6300.0 * b) / 1403.0;
            const auto linrgb = matrixMultiply(
                { inverseChromaticAdaptation(ra), inverseChromaticAdaptation(ga), inverseChromaticAdaptation(ba) },
                kLinrgbFromScaledDiscount);
            if (linrgb[0] < 0.0 || linrgb[1] < 0.0 || linrgb[2] < 0.0)
                return 0;
            const double fnj = kYFromLinrgb[0] * linrgb[0] + kYFromLinrgb[1] * linrgb[1] + kYFromLinrgb[2] * linrgb[2];
            if (fnj <= 0.0)
                return 0;
            if (iter == 4 || std::abs(fnj - y) < 0.002) {
                if (linrgb[0] > 100.01 || linrgb[1] > 100.01 || linrgb[2] > 100.01)
                    return 0;
                return argbFromLinrgb(linrgb);
            }
            j = j - (fnj - y) * j / (2.0 * fnj);
        }
        return 0;
    }

    static uint32_t solveToInt(double hueDegrees, double chroma, double lstar) {
        if (chroma < 0.0001 || lstar < 0.0001 || lstar > 99.9999)
            return argbFromLstar(lstar);
        const double hd = sanitizeDegreesDouble(hueDegrees);
        const double hr = hd / 180.0 * kPi;
        const double y = yFromLstar(lstar);
        const uint32_t exact = findResultByJ(hr, chroma, y);
        if (exact != 0)
            return exact;
        return argbFromLinrgb(bisectToLimit(y, hr));
    }
};

struct Hct {
    double hue = 0.0;
    double chroma = 0.0;
    double tone = 0.0;
    uint32_t argb = 0;

    static Hct fromInt(uint32_t c) {
        const Cam16 cam = Cam16::fromInt(c);
        return { cam.hue, cam.chroma, lstarFromArgb(c), c };
    }

    static Hct fromHct(double h, double c, double t) {
        return fromInt(HctSolver::solveToInt(h, c, t));
    }

    static bool isBlue(double h) { return h >= 250.0 && h < 270.0; }
    static bool isYellow(double h) { return h >= 105.0 && h < 125.0; }
    static bool isCyan(double h) { return h >= 170.0 && h < 207.0; }
};

Hct fixIfDisliked(const Hct& hct) {
    const double rh = pyRound(hct.hue);
    const double rc = pyRound(hct.chroma);
    const double rt = pyRound(hct.tone);
    if (rh >= 90.0 && rh <= 111.0 && rc > 16.0 && rt < 65.0)
        return Hct::fromHct(hct.hue, hct.chroma, 70.0);
    return hct;
}

class TemperatureCache {
public:
    explicit TemperatureCache(const Hct& input)
        : m_input(input) {
        m_hctsByHue.reserve(361);
        for (int h = 0; h <= 360; ++h)
            m_hctsByHue.push_back(Hct::fromHct(static_cast<double>(h), input.chroma, input.tone));

        m_allWithInput = m_hctsByHue;
        m_allWithInput.push_back(input);
        m_temps.reserve(m_allWithInput.size());
        for (const auto& c : m_allWithInput)
            m_temps.push_back(rawTemperature(c));

        m_coldestIdx = 0;
        m_warmestIdx = 0;
        for (size_t i = 1; i < m_temps.size(); ++i) {
            if (m_temps[i] < m_temps[m_coldestIdx])
                m_coldestIdx = i;
            if (m_temps[i] > m_temps[m_warmestIdx])
                m_warmestIdx = i;
        }
    }

    std::vector<Hct> analogous(int count = 5, int divisions = 12) const {
        const int startHue = static_cast<int>(pyRound(m_input.hue));
        const Hct& startHct = m_hctsByHue[static_cast<size_t>(startHue)];
        double lastTemp = relativeTemperature(static_cast<size_t>(startHue));
        std::vector<Hct> allColors{ startHct };

        double absTotalDelta = 0.0;
        for (int i = 0; i < 360; ++i) {
            const int hue = sanitizeDegreesInt(startHue + i);
            const double temp = relativeTemperature(static_cast<size_t>(hue));
            absTotalDelta += std::abs(temp - lastTemp);
            lastTemp = temp;
        }

        int hueAddend = 1;
        const double tempStep = absTotalDelta / static_cast<double>(divisions);
        double totalTempDelta = 0.0;
        lastTemp = relativeTemperature(static_cast<size_t>(startHue));

        while (static_cast<int>(allColors.size()) < divisions) {
            const int hue = sanitizeDegreesInt(startHue + hueAddend);
            const Hct& hct = m_hctsByHue[static_cast<size_t>(hue)];
            const double temp = relativeTemperature(static_cast<size_t>(hue));
            totalTempDelta += std::abs(temp - lastTemp);
            double desired = static_cast<double>(allColors.size()) * tempStep;
            bool satisfied = totalTempDelta >= desired;
            int idxAddend = 1;
            while (satisfied && static_cast<int>(allColors.size()) < divisions) {
                allColors.push_back(hct);
                desired = static_cast<double>(allColors.size() + idxAddend) * tempStep;
                satisfied = totalTempDelta >= desired;
                ++idxAddend;
            }
            lastTemp = temp;
            ++hueAddend;
            if (hueAddend > 360) {
                while (static_cast<int>(allColors.size()) < divisions)
                    allColors.push_back(hct);
                break;
            }
        }

        std::vector<Hct> answers{ m_input };
        const int n = static_cast<int>(allColors.size());
        const int incCount = static_cast<int>(std::floor((count - 1) / 2.0));
        for (int i = 1; i <= incCount; ++i) {
            int idx = -i;
            while (idx < 0)
                idx += n;
            idx %= n;
            answers.insert(answers.begin(), allColors[static_cast<size_t>(idx)]);
        }
        const int decCount = count - incCount - 1;
        for (int i = 1; i <= decCount; ++i) {
            int idx = i % n;
            answers.push_back(allColors[static_cast<size_t>(idx)]);
        }
        return answers;
    }

    Hct complement() const {
        const double coldestHue = m_allWithInput[m_coldestIdx].hue;
        const double coldestTemp = m_temps[m_coldestIdx];
        const double warmestHue = m_allWithInput[m_warmestIdx].hue;
        const double warmestTemp = m_temps[m_warmestIdx];
        const double rangeTemp = warmestTemp - coldestTemp;
        const bool cw = isBetween(m_input.hue, coldestHue, warmestHue);
        const double startHue = cw ? warmestHue : coldestHue;
        const double endHue = cw ? coldestHue : warmestHue;

        double smallestError = 1000.0;
        Hct answer = m_hctsByHue[static_cast<size_t>(pyRound(m_input.hue))];
        const double compRel = 1.0 - relativeTemperature(m_allWithInput.size() - 1);

        for (int add = 0; add <= 360; ++add) {
            const double hue = sanitizeDegreesDouble(startHue + static_cast<double>(add));
            if (!isBetween(hue, startHue, endHue))
                continue;
            const size_t idx = static_cast<size_t>(pyRound(hue));
            const double rel = (m_temps[idx] - coldestTemp) / rangeTemp;
            const double err = std::abs(compRel - rel);
            if (err < smallestError) {
                smallestError = err;
                answer = m_hctsByHue[idx];
            }
        }
        return answer;
    }

private:
    static bool isBetween(double angle, double a, double b) {
        return (a < b) ? (a <= angle && angle <= b) : (a <= angle || angle <= b);
    }

    static double rawTemperature(const Hct& color) {
        const auto lab = labFromArgb(color.argb);
        const double hue = sanitizeDegreesDouble(std::atan2(lab[2], lab[1]) * 180.0 / kPi);
        const double chroma = std::sqrt(lab[1] * lab[1] + lab[2] * lab[2]);
        return -0.5 + 0.02 * std::pow(chroma, 1.07) * std::cos(sanitizeDegreesDouble(hue - 50.0) * kPi / 180.0);
    }

    double relativeTemperature(size_t idx) const {
        const double range = m_temps[m_warmestIdx] - m_temps[m_coldestIdx];
        if (range == 0.0)
            return 0.5;
        return (m_temps[idx] - m_temps[m_coldestIdx]) / range;
    }

    Hct m_input;
    std::vector<Hct> m_hctsByHue;
    std::vector<Hct> m_allWithInput;
    std::vector<double> m_temps;
    size_t m_coldestIdx = 0;
    size_t m_warmestIdx = 0;
};

struct Contrast {
    static double ratioOfYs(double y1, double y2) {
        const double lighter = std::max(y1, y2);
        const double darker = (lighter == y2) ? y1 : y2;
        return (lighter + 5.0) / (darker + 5.0);
    }

    static double ratioOfTones(double a, double b) {
        return ratioOfYs(yFromLstar(clampDouble(0.0, 100.0, a)), yFromLstar(clampDouble(0.0, 100.0, b)));
    }

    static double lighter(double tone, double ratio) {
        if (tone < 0.0 || tone > 100.0)
            return -1.0;
        const double darkY = yFromLstar(tone);
        const double lightY = ratio * (darkY + 5.0) - 5.0;
        const double realC = ratioOfYs(lightY, darkY);
        if (realC < ratio && std::abs(realC - ratio) > 0.04)
            return -1.0;
        const double ret = lstarFromY(lightY) + 0.4;
        return (ret < 0.0 || ret > 100.0) ? -1.0 : ret;
    }

    static double darker(double tone, double ratio) {
        if (tone < 0.0 || tone > 100.0)
            return -1.0;
        const double lightY = yFromLstar(tone);
        const double darkY = ((lightY + 5.0) / ratio) - 5.0;
        const double realC = ratioOfYs(lightY, darkY);
        if (realC < ratio && std::abs(realC - ratio) > 0.04)
            return -1.0;
        const double ret = lstarFromY(darkY) - 0.4;
        return (ret < 0.0 || ret > 100.0) ? -1.0 : ret;
    }

    static double lighterUnsafe(double tone, double ratio) {
        const double v = lighter(tone, ratio);
        return v < 0.0 ? 100.0 : v;
    }

    static double darkerUnsafe(double tone, double ratio) {
        const double v = darker(tone, ratio);
        return v < 0.0 ? 0.0 : v;
    }
};

struct ContrastCurve {
    double low = 1.0;
    double normal = 1.0;
    double medium = 1.0;
    double high = 1.0;

    double get(double contrastLevel) const {
        if (contrastLevel <= -1.0)
            return low;
        if (contrastLevel < 0.0)
            return lerp(low, normal, contrastLevel + 1.0);
        if (contrastLevel < 0.5)
            return lerp(normal, medium, contrastLevel / 0.5);
        if (contrastLevel < 1.0)
            return lerp(medium, high, (contrastLevel - 0.5) / 0.5);
        return high;
    }
};

ContrastCurve curveFor2025(double dc) {
    if (dc == 1.5) return { 1.5, 1.5, 3, 5.5 };
    if (dc == 3.0) return { 3, 3, 4.5, 7 };
    if (dc == 4.5) return { 4.5, 4.5, 7, 11 };
    if (dc == 6.0) return { 6, 6, 7, 11 };
    if (dc == 7.0) return { 7, 7, 11, 21 };
    if (dc == 9.0) return { 9, 9, 11, 21 };
    if (dc == 11.0) return { 11, 11, 21, 21 };
    if (dc == 21.0) return { 21, 21, 21, 21 };
    return { dc, dc, 7, 21 };
}

class KeyColor {
public:
    KeyColor(double hue, double reqChroma)
        : m_hue(hue), m_reqChroma(reqChroma) {}

    Hct create() {
        constexpr int pivotTone = 50;
        constexpr int step = 1;
        constexpr double eps = 0.01;
        int lower = 0;
        int upper = 100;
        while (lower < upper) {
            const int mid = (lower + upper) / 2;
            const bool ascending = maxChroma(mid) < maxChroma(mid + step);
            const bool sufficient = maxChroma(mid) >= m_reqChroma - eps;
            if (sufficient) {
                if (std::abs(lower - pivotTone) < std::abs(upper - pivotTone)) {
                    upper = mid;
                } else {
                    if (lower == mid)
                        return Hct::fromHct(m_hue, m_reqChroma, static_cast<double>(lower));
                    lower = mid;
                }
            } else {
                if (ascending)
                    lower = mid + step;
                else
                    upper = mid;
            }
        }
        return Hct::fromHct(m_hue, m_reqChroma, static_cast<double>(lower));
    }

private:
    double maxChroma(int tone) {
        auto it = m_cache.find(tone);
        if (it != m_cache.end())
            return it->second;
        const double c = Hct::fromHct(m_hue, 200.0, static_cast<double>(tone)).chroma;
        m_cache.emplace(tone, c);
        return c;
    }

    double m_hue = 0.0;
    double m_reqChroma = 0.0;
    std::unordered_map<int, double> m_cache;
};

struct TonalPalette {
    double hue = 0.0;
    double chroma = 0.0;
    Hct keyColor{};

    static TonalPalette fromHct(const Hct& hct) {
        return { hct.hue, hct.chroma, hct };
    }

    static TonalPalette fromHueAndChroma(double h, double c) {
        return { h, c, KeyColor(h, c).create() };
    }

    Hct getHct(double t) const {
        if (t == 99.0 && Hct::isYellow(hue)) {
            const uint32_t a1 = HctSolver::solveToInt(hue, chroma, 98.0);
            const uint32_t a2 = HctSolver::solveToInt(hue, chroma, 100.0);
            const int r = static_cast<int>(pyRound((redFromArgb(a1) + redFromArgb(a2)) / 2.0));
            const int g = static_cast<int>(pyRound((greenFromArgb(a1) + greenFromArgb(a2)) / 2.0));
            const int b = static_cast<int>(pyRound((blueFromArgb(a1) + blueFromArgb(a2)) / 2.0));
            return Hct::fromInt(argbFromRgb(r, g, b));
        }
        return Hct::fromHct(hue, chroma, t);
    }
};

struct DynamicScheme;

enum class TonePolarity { Darker, Lighter, Nearer, Farther, RelativeDarker, RelativeLighter };
enum class DeltaConstraint { Exact, Nearer, Farther };

struct ToneDeltaPair {
    QString roleA;
    QString roleB;
    double delta = 0.0;
    TonePolarity polarity = TonePolarity::Nearer;
    bool stayTogether = true;
    DeltaConstraint constraint = DeltaConstraint::Exact;
};

struct DynamicColorDef {
    QString name;
    bool isBackground = false;
    std::function<const TonalPalette&(const DynamicScheme&)> palette;
    std::function<double(const DynamicScheme&)> tone;
    std::function<double(const DynamicScheme&)> chromaMultiplier;
    QString background;
    std::function<QString(const DynamicScheme&)> backgroundFn;
    QString secondBackground;
    std::function<bool(const DynamicScheme&, ContrastCurve&)> contrastCurveFn;
    std::function<bool(const DynamicScheme&, ToneDeltaPair&)> toneDeltaPairFn;

    QString resolveBackground(const DynamicScheme& s) const {
        if (backgroundFn)
            return backgroundFn(s);
        return background;
    }
};

enum class SpecVersion { Spec2021, Spec2025, Spec2026 };

struct DynamicScheme {
    uint32_t sourceColorArgb = 0;
    Hct sourceColorHct{};
    M3Variant variant = M3Variant::TonalSpot;
    bool isDark = false;
    SpecVersion spec = SpecVersion::Spec2025;
    double contrastLevel = 0.0;

    TonalPalette primaryPalette;
    TonalPalette secondaryPalette;
    TonalPalette tertiaryPalette;
    TonalPalette neutralPalette;
    TonalPalette neutralVariantPalette;
    TonalPalette errorPalette;

    static double piecewiseHue(double srcHue, const std::vector<double>& bp, const std::vector<double>& hues) {
        const size_t size = std::min(bp.size() - 1, hues.size());
        for (size_t i = 0; i < size; ++i) {
            if (srcHue >= bp[i] && srcHue < bp[i + 1])
                return sanitizeDegreesDouble(hues[i]);
        }
        return srcHue;
    }

    static double rotatedHue(double srcHue, const std::vector<double>& bp, const std::vector<double>& rots) {
        double r = piecewiseHue(srcHue, bp, rots);
        if (std::min(bp.size() - 1, rots.size()) == 0)
            r = 0.0;
        return sanitizeDegreesDouble(srcHue + r);
    }

    static SpecVersion specForVariant(M3Variant v) {
        if (v == M3Variant::Cmf)
            return SpecVersion::Spec2026;
        if (v == M3Variant::TonalSpot || v == M3Variant::Vibrant || v == M3Variant::Expressive || v == M3Variant::Neutral)
            return SpecVersion::Spec2025;
        return SpecVersion::Spec2021;
    }

    static double cmfErrorHue(double primaryHue, double tertiaryHue) {
        if (primaryHue <= 8.0) {
            return tertiaryHue <= 24.0 ? 28.0 : (tertiaryHue <= 32.0 ? 16.0 : 20.0);
        } else if (primaryHue <= 16.0) {
            return tertiaryHue <= 24.0 ? 32.0 : (tertiaryHue <= 32.0 ? 20.0 : 24.0);
        } else if (primaryHue <= 20.0) {
            return tertiaryHue <= 28.0 ? 32.0 : (tertiaryHue <= 32.0 ? 24.0 : 28.0);
        } else if (primaryHue <= 28.0) {
            return tertiaryHue <= 24.0 ? 32.0 : 16.0;
        } else if (primaryHue <= 32.0) {
            return tertiaryHue <= 20.0 ? 24.0 : (tertiaryHue <= 28.0 ? 16.0 : 20.0);
        } else if (primaryHue <= 40.0) {
            return (tertiaryHue > 20.0 && tertiaryHue <= 28.0) ? 16.0 : 24.0;
        } else if (primaryHue <= 152.0) {
            return (tertiaryHue > 24.0 && tertiaryHue <= 36.0) ? 20.0 : 32.0;
        } else if (primaryHue <= 272.0) {
            return (tertiaryHue > 20.0 && tertiaryHue <= 28.0) ? 16.0 : 24.0;
        } else {
            return (tertiaryHue > 12.0 && tertiaryHue <= 28.0) ? 32.0 : 16.0;
        }
    }

    static void initPalettesCmf(DynamicScheme& s) {
        const double h = s.sourceColorHct.hue;
        const double c = s.sourceColorHct.chroma;
        s.primaryPalette = TonalPalette::fromHueAndChroma(h, c);
        s.secondaryPalette = TonalPalette::fromHueAndChroma(h, c * 0.5);
        s.tertiaryPalette = TonalPalette::fromHueAndChroma(h, c * 0.75);
        s.neutralPalette = TonalPalette::fromHueAndChroma(h, c * 0.2);
        s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, c * 0.2);
        s.errorPalette = TonalPalette::fromHueAndChroma(cmfErrorHue(h, s.tertiaryPalette.hue), std::max(c, 50.0));
    }

    static DynamicScheme create(const Hct& src, bool dark, M3Variant var, double contrastLevel = 0.0) {
        DynamicScheme s;
        s.sourceColorArgb = src.argb;
        s.sourceColorHct = src;
        s.variant = var;
        s.isDark = dark;
        s.spec = specForVariant(var);
        s.contrastLevel = clampDouble(-1.0, 1.0, contrastLevel);

        if (s.spec == SpecVersion::Spec2026) {
            initPalettesCmf(s);
        } else if (s.spec == SpecVersion::Spec2025) {
            initPalettes2025(s);
        } else {
            initPalettes2021(s);
        }
        return s;
    }

    static void initPalettes2021(DynamicScheme& s) {
        const double h = s.sourceColorHct.hue;
        const double c = s.sourceColorHct.chroma;

        switch (s.variant) {
        case M3Variant::Content:
        case M3Variant::Fidelity:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, c);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, std::max(c - 32.0, c * 0.5));
            s.tertiaryPalette = TonalPalette::fromHct(fixIfDisliked(
                (s.variant == M3Variant::Content) ? TemperatureCache(s.sourceColorHct).analogous(3, 6)[2]
                                                  : TemperatureCache(s.sourceColorHct).complement()));
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, c / 8.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, c / 8.0 + 4.0);
            break;
        case M3Variant::FruitSalad:
            s.primaryPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h - 50.0), 48.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h - 50.0), 36.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(h, 36.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 10.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 16.0);
            break;
        case M3Variant::Monochrome:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            break;
        case M3Variant::Neutral:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 12.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, 8.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(h, 16.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 2.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 2.0);
            break;
        case M3Variant::Rainbow:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 48.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, 16.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h + 60.0), 24.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 0.0);
            break;
        case M3Variant::TonalSpot:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 36.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, 16.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h + 60.0), 24.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 6.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 8.0);
            break;
        case M3Variant::Expressive:
            s.primaryPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h + 240.0), 40.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 21, 51, 121, 151, 191, 271, 321, 360 }, { 45, 95, 45, 20, 45, 90, 45, 45, 45 }), 24.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 21, 51, 121, 151, 191, 271, 321, 360 }, { 120, 120, 20, 45, 20, 15, 20, 120, 120 }), 32.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h + 15.0), 8.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(sanitizeDegreesDouble(h + 15.0), 12.0);
            break;
        case M3Variant::Vibrant:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 200.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 41, 61, 101, 131, 181, 251, 301, 360 }, { 18, 15, 10, 12, 15, 18, 15, 12, 12 }), 24.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 41, 61, 101, 131, 181, 251, 301, 360 }, { 35, 30, 20, 25, 30, 35, 30, 25, 25 }), 32.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 10.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 12.0);
            break;
        case M3Variant::Cmf:
            initPalettesCmf(s);
            return;
        }
        s.errorPalette = TonalPalette::fromHueAndChroma(25.0, 84.0);
    }

    static double expressiveNeutralHue2025(double srcHue) {
        return rotatedHue(srcHue, { 0, 71, 124, 253, 278, 300, 360 }, { 10, 0, 10, 0, 10, 0 });
    }
    static double expressiveNeutralChroma2025(double srcHue, bool dark) {
        const double nh = expressiveNeutralHue2025(srcHue);
        return (dark && Hct::isYellow(nh)) ? 6.0 : (dark ? 14.0 : 18.0);
    }
    static double vibrantNeutralHue2025(double srcHue) {
        return rotatedHue(srcHue, { 0, 38, 105, 140, 333, 360 }, { -14, 10, -14, 10, -14 });
    }

    static void initPalettes2025(DynamicScheme& s) {
        const double h = s.sourceColorHct.hue;
        switch (s.variant) {
        case M3Variant::Neutral:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, Hct::isBlue(h) ? 12.0 : 8.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, Hct::isBlue(h) ? 6.0 : 4.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 38, 105, 161, 204, 278, 333, 360 }, { -32, 26, 10, -39, 24, -15, -32 }), 20.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 1.4);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 1.4 * 2.2);
            break;
        case M3Variant::TonalSpot:
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, s.isDark ? 26.0 : 32.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(h, 16.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 20, 71, 161, 333, 360 }, { -40, 48, -32, 40, -32 }), 28.0);
            s.neutralPalette = TonalPalette::fromHueAndChroma(h, 5.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(h, 5.0 * 1.7);
            break;
        case M3Variant::Expressive: {
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, s.isDark ? 36.0 : 48.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 105, 140, 204, 253, 278, 300, 333, 360 }, { -160, 155, -100, 96, -96, -156, -165, -160 }),
                s.isDark ? 16.0 : 24.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 105, 140, 204, 253, 278, 300, 333, 360 }, { -165, 160, -105, 101, -101, -160, -170, -165 }),
                48.0);
            const double nh = expressiveNeutralHue2025(h);
            const double nc = expressiveNeutralChroma2025(h, s.isDark);
            s.neutralPalette = TonalPalette::fromHueAndChroma(nh, nc);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(
                nh, nc * ((nh >= 105.0 && nh < 125.0) ? 1.6 : 2.3));
            break;
        }
        case M3Variant::Vibrant: {
            s.primaryPalette = TonalPalette::fromHueAndChroma(h, 74.0);
            s.secondaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 38, 105, 140, 333, 360 }, { -14, 10, -14, 10, -14 }), 56.0);
            s.tertiaryPalette = TonalPalette::fromHueAndChroma(
                rotatedHue(h, { 0, 38, 71, 105, 140, 161, 253, 333, 360 }, { -72, 35, 24, -24, 62, 50, 62, -72 }), 56.0);
            const double nh = vibrantNeutralHue2025(h);
            s.neutralPalette = TonalPalette::fromHueAndChroma(nh, 28.0);
            s.neutralVariantPalette = TonalPalette::fromHueAndChroma(nh, 28.0 * 1.29);
            break;
        }
        default:
            initPalettes2021(s);
            return;
        }

        const double errHue = piecewiseHue(h, { 0, 3, 13, 23, 33, 43, 153, 273, 360 }, { 12, 22, 32, 12, 22, 32, 22, 12 });
        if (s.variant == M3Variant::Neutral)
            s.errorPalette = TonalPalette::fromHueAndChroma(errHue, 50.0);
        else if (s.variant == M3Variant::TonalSpot)
            s.errorPalette = TonalPalette::fromHueAndChroma(errHue, 60.0);
        else if (s.variant == M3Variant::Expressive)
            s.errorPalette = TonalPalette::fromHueAndChroma(errHue, 64.0);
        else
            s.errorPalette = TonalPalette::fromHueAndChroma(errHue, 80.0);
    }
};

double findBestToneForChroma(double hue, double chroma, double tone, bool dec) {
    double ans = tone;
    Hct best = Hct::fromHct(hue, chroma, ans);
    while (best.chroma < chroma) {
        if (tone < 0.0 || tone > 100.0)
            break;
        tone += dec ? -1.0 : 1.0;
        const Hct cand = Hct::fromHct(hue, chroma, tone);
        if (best.chroma < cand.chroma) {
            best = cand;
            ans = tone;
        }
    }
    return ans;
}

double tMaxC(const TonalPalette& pal, double lo = 0.0, double hi = 100.0, double mult = 1.0) {
    return clampDouble(lo, hi, findBestToneForChroma(pal.hue, pal.chroma * mult, 100.0, true));
}

double tMinC(const TonalPalette& pal, double lo = 0.0, double hi = 100.0) {
    return clampDouble(lo, hi, findBestToneForChroma(pal.hue, pal.chroma, 0.0, false));
}

double findDesiredChromaByTone(double hue, double chroma, double tone, bool dec) {
    double ans = tone;
    Hct closest = Hct::fromHct(hue, chroma, tone);
    if (closest.chroma < chroma) {
        double peak = closest.chroma;
        while (closest.chroma < chroma) {
            ans += dec ? -1.0 : 1.0;
            const Hct pot = Hct::fromHct(hue, chroma, ans);
            if (peak > pot.chroma)
                break;
            if (std::abs(pot.chroma - chroma) < 0.4)
                break;
            if (std::abs(pot.chroma - chroma) < std::abs(closest.chroma - chroma))
                closest = pot;
            peak = std::max(peak, pot.chroma);
        }
    }
    return ans;
}

bool tonePrefersLightFg(double t) { return pyRound(t) < 60.0; }
bool toneAllowsLightFg(double t) { return pyRound(t) <= 49.0; }

double foregroundTone(double bgTone, double ratio) {
    const double lt = Contrast::lighterUnsafe(bgTone, ratio);
    const double dt = Contrast::darkerUnsafe(bgTone, ratio);
    const double lr = Contrast::ratioOfTones(lt, bgTone);
    const double dr = Contrast::ratioOfTones(dt, bgTone);
    if (tonePrefersLightFg(bgTone)) {
        const bool neg = std::abs(lr - dr) < 0.1 && lr < ratio && dr < ratio;
        return (lr >= ratio || lr >= dr || neg) ? lt : dt;
    }
    return (dr >= ratio || dr >= lr) ? dt : lt;
}

double enableLightForeground(double t) {
    return (tonePrefersLightFg(t) && !toneAllowsLightFg(t)) ? 49.0 : t;
}

class SpecEvaluator {
public:
    explicit SpecEvaluator(SpecVersion spec)
        : m_spec(spec)
        , m_is2025Plus(spec != SpecVersion::Spec2021) {
        build2021Defs();
        if (m_is2025Plus)
            apply2025Overrides();
        if (spec == SpecVersion::Spec2026)
            apply2026Overrides();
    }

    double getTone(const QString& name, const DynamicScheme& s) {
        const auto& def = m_defs.at(name);

        auto initialToneOf = [&](const QString& cname) -> double {
            const auto& d = m_defs.at(cname);
            if (d.tone)
                return d.tone(s);
            const QString bg = d.resolveBackground(s);
            if (bg.isEmpty())
                return 50.0;
            return getTone(bg, s);
        };

        if (!m_is2025Plus) {
            ToneDeltaPair tdp;
            if (def.toneDeltaPairFn && def.toneDeltaPairFn(s, tdp)) {
                const bool dec = s.contrastLevel < 0.0;
                const bool aIsNearer =
                    tdp.polarity == TonePolarity::Nearer ||
                    (tdp.polarity == TonePolarity::Lighter && !s.isDark) ||
                    (tdp.polarity == TonePolarity::Darker && s.isDark);
                const QString& nearerName = aIsNearer ? tdp.roleA : tdp.roleB;
                const QString& fartherName = aIsNearer ? tdp.roleB : tdp.roleA;
                const auto& nearerDef = m_defs.at(nearerName);
                const auto& fartherDef = m_defs.at(fartherName);
                const bool amNearer = (name == nearerName);
                const double expDir = s.isDark ? 1.0 : -1.0;

                double nTone = initialToneOf(nearerName);
                double fTone = initialToneOf(fartherName);

                const QString bgName = def.resolveBackground(s);
                ContrastCurve nCurve{}, fCurve{};
                if (!bgName.isEmpty() && nearerDef.contrastCurveFn && nearerDef.contrastCurveFn(s, nCurve) &&
                    fartherDef.contrastCurveFn && fartherDef.contrastCurveFn(s, fCurve)) {
                    const double bgTone = getTone(bgName, s);
                    const double nC = nCurve.get(s.contrastLevel);
                    const double fC = fCurve.get(s.contrastLevel);
                    if (Contrast::ratioOfTones(bgTone, nTone) < nC)
                        nTone = foregroundTone(bgTone, nC);
                    if (Contrast::ratioOfTones(bgTone, fTone) < fC)
                        fTone = foregroundTone(bgTone, fC);
                    if (dec) {
                        nTone = foregroundTone(bgTone, nC);
                        fTone = foregroundTone(bgTone, fC);
                    }
                }

                if ((fTone - nTone) * expDir < tdp.delta) {
                    fTone = clampDouble(0.0, 100.0, nTone + tdp.delta * expDir);
                    if ((fTone - nTone) * expDir < tdp.delta)
                        nTone = clampDouble(0.0, 100.0, fTone - tdp.delta * expDir);
                }

                if (50.0 <= nTone && nTone < 60.0) {
                    if (expDir > 0.0) {
                        nTone = 60.0;
                        fTone = std::max(fTone, nTone + tdp.delta * expDir);
                    } else {
                        nTone = 49.0;
                        fTone = std::min(fTone, nTone + tdp.delta * expDir);
                    }
                } else if (50.0 <= fTone && fTone < 60.0) {
                    if (tdp.stayTogether) {
                        if (expDir > 0.0) {
                            nTone = 60.0;
                            fTone = std::max(fTone, nTone + tdp.delta * expDir);
                        } else {
                            nTone = 49.0;
                            fTone = std::min(fTone, nTone + tdp.delta * expDir);
                        }
                    } else {
                        fTone = (expDir > 0.0) ? 60.0 : 49.0;
                    }
                }
                return amNearer ? nTone : fTone;
            } else {
                double ans = initialToneOf(name);
                const QString bgName = def.resolveBackground(s);
                ContrastCurve cc{};
                if (bgName.isEmpty() || !def.contrastCurveFn || !def.contrastCurveFn(s, cc))
                    return ans;
                const double bgTone = getTone(bgName, s);
                const double desRatio = cc.get(s.contrastLevel);
                if (Contrast::ratioOfTones(bgTone, ans) < desRatio || s.contrastLevel < 0.0)
                    ans = foregroundTone(bgTone, desRatio);
                if (def.isBackground && 50.0 <= ans && ans < 60.0)
                    ans = (Contrast::ratioOfTones(49.0, bgTone) >= desRatio) ? 49.0 : 60.0;
                if (def.secondBackground.isEmpty())
                    return ans;
                const double bgTone1 = bgTone;
                const double bgTone2 = getTone(def.secondBackground, s);
                const double upper = std::max(bgTone1, bgTone2);
                const double lower = std::min(bgTone1, bgTone2);
                if (Contrast::ratioOfTones(upper, ans) >= desRatio && Contrast::ratioOfTones(lower, ans) >= desRatio)
                    return ans;
                const double lightOpt = Contrast::lighter(upper, desRatio);
                const double darkOpt = Contrast::darker(lower, desRatio);
                if (tonePrefersLightFg(bgTone1) || tonePrefersLightFg(bgTone2))
                    return lightOpt < 0.0 ? 100.0 : lightOpt;
                int availCount = (lightOpt >= 0.0 ? 1 : 0) + (darkOpt >= 0.0 ? 1 : 0);
                if (availCount == 1)
                    return lightOpt >= 0.0 ? lightOpt : darkOpt;
                return darkOpt < 0.0 ? 0.0 : darkOpt;
            }
        } else {
            const bool isFixedDim = name.endsWith(QStringLiteral("FixedDim"));
            ToneDeltaPair tdp;
            if (def.toneDeltaPairFn && def.toneDeltaPairFn(s, tdp)) {
                double absDelta = tdp.delta;
                if (tdp.polarity == TonePolarity::Darker ||
                    (tdp.polarity == TonePolarity::RelativeLighter && s.isDark) ||
                    (tdp.polarity == TonePolarity::RelativeDarker && !s.isDark)) {
                    absDelta = -tdp.delta;
                }
                const bool amA = (name == tdp.roleA);
                const QString& selfName = amA ? tdp.roleA : tdp.roleB;
                const QString& refName = amA ? tdp.roleB : tdp.roleA;
                double selfTone = initialToneOf(selfName);
                const double refTone = getTone(refName, s);
                const double relDelta = absDelta * (amA ? 1.0 : -1.0);

                if (tdp.constraint == DeltaConstraint::Exact) {
                    selfTone = clampDouble(0.0, 100.0, refTone + relDelta);
                } else if (tdp.constraint == DeltaConstraint::Nearer) {
                    if (relDelta > 0.0)
                        selfTone = clampDouble(0.0, 100.0, clampDouble(refTone, refTone + relDelta, selfTone));
                    else
                        selfTone = clampDouble(0.0, 100.0, clampDouble(refTone + relDelta, refTone, selfTone));
                } else {
                    if (relDelta > 0.0)
                        selfTone = clampDouble(refTone + relDelta, 100.0, selfTone);
                    else
                        selfTone = clampDouble(0.0, refTone + relDelta, selfTone);
                }

                const QString bgName = def.resolveBackground(s);
                ContrastCurve cc{};
                if (!bgName.isEmpty() && def.contrastCurveFn && def.contrastCurveFn(s, cc)) {
                    const double bgTone = getTone(bgName, s);
                    const double sc = cc.get(s.contrastLevel);
                    if (!(Contrast::ratioOfTones(bgTone, selfTone) >= sc && s.contrastLevel >= 0.0))
                        selfTone = foregroundTone(bgTone, sc);
                }
                if (def.isBackground && !isFixedDim) {
                    selfTone = (selfTone >= 57.0) ? clampDouble(65.0, 100.0, selfTone) : clampDouble(0.0, 49.0, selfTone);
                }
                return selfTone;
            } else {
                double ans = initialToneOf(name);
                const QString bgName = def.resolveBackground(s);
                ContrastCurve cc{};
                if (bgName.isEmpty() || !def.contrastCurveFn || !def.contrastCurveFn(s, cc))
                    return ans;
                const double bgTone = getTone(bgName, s);
                const double desRatio = cc.get(s.contrastLevel);
                if (!(Contrast::ratioOfTones(bgTone, ans) >= desRatio && s.contrastLevel >= 0.0))
                    ans = foregroundTone(bgTone, desRatio);
                if (def.isBackground && !isFixedDim) {
                    ans = (ans >= 57.0) ? clampDouble(65.0, 100.0, ans) : clampDouble(0.0, 49.0, ans);
                }
                if (def.secondBackground.isEmpty())
                    return ans;
                const double bgTone1 = bgTone;
                const double bgTone2 = getTone(def.secondBackground, s);
                const double upper = std::max(bgTone1, bgTone2);
                const double lower = std::min(bgTone1, bgTone2);
                if (Contrast::ratioOfTones(upper, ans) >= desRatio && Contrast::ratioOfTones(lower, ans) >= desRatio)
                    return ans;
                const double lightOpt = Contrast::lighter(upper, desRatio);
                const double darkOpt = Contrast::darker(lower, desRatio);
                if (tonePrefersLightFg(bgTone1) || tonePrefersLightFg(bgTone2))
                    return lightOpt < 0.0 ? 100.0 : lightOpt;
                int availCount = (lightOpt >= 0.0 ? 1 : 0) + (darkOpt >= 0.0 ? 1 : 0);
                if (availCount == 1)
                    return lightOpt >= 0.0 ? lightOpt : darkOpt;
                return darkOpt < 0.0 ? 0.0 : darkOpt;
            }
        }
    }

    Hct getHct(const QString& name, const DynamicScheme& s) {
        const auto& def = m_defs.at(name);
        const double t = getTone(name, s);
        const auto& pal = def.palette(s);
        if (!m_is2025Plus)
            return pal.getHct(t);
        const double mult = def.chromaMultiplier ? def.chromaMultiplier(s) : 1.0;
        return Hct::fromHct(pal.hue, pal.chroma * mult, t);
    }

    std::vector<QString> roleNames() const {
        std::vector<QString> out;
        out.reserve(m_defs.size());
        for (const auto& [k, _] : m_defs)
            out.push_back(k);
        return out;
    }

private:
    static bool isFidelity(const DynamicScheme& s) {
        return s.variant == M3Variant::Fidelity || s.variant == M3Variant::Content;
    }
    static bool isMono(const DynamicScheme& s) { return s.variant == M3Variant::Monochrome; }
    static QString highestSurfaceName(const DynamicScheme& s) {
        return s.isDark ? QStringLiteral("surfaceBright") : QStringLiteral("surfaceDim");
    }

    void add(DynamicColorDef d) {
        const QString n = d.name;
        m_defs.insert_or_assign(n, std::move(d));
    }

    void build2021Defs() {
        auto pri = [](const DynamicScheme& s) -> const TonalPalette& { return s.primaryPalette; };
        auto sec = [](const DynamicScheme& s) -> const TonalPalette& { return s.secondaryPalette; };
        auto ter = [](const DynamicScheme& s) -> const TonalPalette& { return s.tertiaryPalette; };
        auto neu = [](const DynamicScheme& s) -> const TonalPalette& { return s.neutralPalette; };
        auto nva = [](const DynamicScheme& s) -> const TonalPalette& { return s.neutralVariantPalette; };
        auto err = [](const DynamicScheme& s) -> const TonalPalette& { return s.errorPalette; };

        auto curve = [](double lo, double norm, double med, double hi) {
            return [=](const DynamicScheme&, ContrastCurve& c) {
                c = { lo, norm, med, hi };
                return true;
            };
        };

        add({ QStringLiteral("primary_paletteKeyColor"), false, pri, [](const DynamicScheme& s) { return s.primaryPalette.keyColor.tone; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("secondary_paletteKeyColor"), false, sec, [](const DynamicScheme& s) { return s.secondaryPalette.keyColor.tone; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("tertiary_paletteKeyColor"), false, ter, [](const DynamicScheme& s) { return s.tertiaryPalette.keyColor.tone; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("neutral_paletteKeyColor"), false, neu, [](const DynamicScheme& s) { return s.neutralPalette.keyColor.tone; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("neutral_variant_paletteKeyColor"), false, nva, [](const DynamicScheme& s) { return s.neutralVariantPalette.keyColor.tone; }, {}, {}, {}, {}, {}, {} });

        add({ QStringLiteral("background"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 6.0 : 98.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("onBackground"), false, neu, [](const DynamicScheme& s) { return s.isDark ? 90.0 : 10.0; }, {}, QStringLiteral("background"), {}, {}, curve(3, 3, 4.5, 7), {} });
        add({ QStringLiteral("surface"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 6.0 : 98.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceDim"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 6.0 : ContrastCurve{ 87, 87, 80, 75 }.get(s.contrastLevel); }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceBright"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 24, 24, 29, 34 }.get(s.contrastLevel) : 98.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerLowest"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 4, 4, 2, 0 }.get(s.contrastLevel) : 100.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerLow"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 10, 10, 11, 12 }.get(s.contrastLevel) : ContrastCurve{ 96, 96, 96, 95 }.get(s.contrastLevel); }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainer"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 12, 12, 16, 20 }.get(s.contrastLevel) : ContrastCurve{ 94, 94, 92, 90 }.get(s.contrastLevel); }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerHigh"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 17, 17, 21, 25 }.get(s.contrastLevel) : ContrastCurve{ 92, 92, 88, 85 }.get(s.contrastLevel); }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerHighest"), true, neu, [](const DynamicScheme& s) { return s.isDark ? ContrastCurve{ 22, 22, 26, 30 }.get(s.contrastLevel) : ContrastCurve{ 90, 90, 84, 80 }.get(s.contrastLevel); }, {}, {}, {}, {}, {}, {} });

        add({ QStringLiteral("onSurface"), false, neu, [](const DynamicScheme& s) { return s.isDark ? 90.0 : 10.0; }, {}, {}, highestSurfaceName, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("surfaceVariant"), true, nva, [](const DynamicScheme& s) { return s.isDark ? 30.0 : 90.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("onSurfaceVariant"), false, nva, [](const DynamicScheme& s) { return s.isDark ? 80.0 : 30.0; }, {}, {}, highestSurfaceName, {}, curve(3, 4.5, 7, 11), {} });
        add({ QStringLiteral("inverseSurface"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 90.0 : 20.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("inverseOnSurface"), false, neu, [](const DynamicScheme& s) { return s.isDark ? 20.0 : 95.0; }, {}, QStringLiteral("inverseSurface"), {}, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("outline"), false, nva, [](const DynamicScheme& s) { return s.isDark ? 60.0 : 50.0; }, {}, {}, highestSurfaceName, {}, curve(1.5, 3, 4.5, 7), {} });
        add({ QStringLiteral("outlineVariant"), false, nva, [](const DynamicScheme& s) { return s.isDark ? 30.0 : 80.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), {} });
        add({ QStringLiteral("shadow"), false, neu, [](const DynamicScheme&) { return 0.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("scrim"), false, neu, [](const DynamicScheme&) { return 0.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceTint"), true, pri, [](const DynamicScheme& s) { return s.isDark ? 80.0 : 40.0; }, {}, {}, {}, {}, {}, {} });

        auto tdNearer = [](const QString& a, const QString& b) {
            return [=](const DynamicScheme&, ToneDeltaPair& p) {
                p = { a, b, 10.0, TonePolarity::Nearer, false, DeltaConstraint::Exact };
                return true;
            };
        };
        auto tdFixed = [](const QString& a, const QString& b) {
            return [=](const DynamicScheme&, ToneDeltaPair& p) {
                p = { a, b, 10.0, TonePolarity::Lighter, true, DeltaConstraint::Exact };
                return true;
            };
        };

        add({ QStringLiteral("primary"), true, pri, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 100.0 : 0.0) : (s.isDark ? 80.0 : 40.0); }, {}, {}, highestSurfaceName, {}, curve(3, 4.5, 7, 7), tdNearer(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("onPrimary"), false, pri, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 10.0 : 90.0) : (s.isDark ? 20.0 : 100.0); }, {}, QStringLiteral("primary"), {}, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("primaryContainer"), true, pri, [](const DynamicScheme& s) { return isFidelity(s) ? s.sourceColorHct.tone : (isMono(s) ? (s.isDark ? 85.0 : 25.0) : (s.isDark ? 30.0 : 90.0)); }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdNearer(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("onPrimaryContainer"), false, pri, [this](const DynamicScheme& s) { return isFidelity(s) ? foregroundTone(m_defs.at(QStringLiteral("primaryContainer")).tone(s), 4.5) : (isMono(s) ? (s.isDark ? 0.0 : 100.0) : (s.isDark ? 90.0 : 30.0)); }, {}, QStringLiteral("primaryContainer"), {}, {}, curve(3, 4.5, 7, 11), {} });
        add({ QStringLiteral("inversePrimary"), false, pri, [](const DynamicScheme& s) { return s.isDark ? 40.0 : 80.0; }, {}, QStringLiteral("inverseSurface"), {}, {}, curve(3, 4.5, 7, 7), {} });

        add({ QStringLiteral("secondary"), true, sec, [](const DynamicScheme& s) { return s.isDark ? 80.0 : 40.0; }, {}, {}, highestSurfaceName, {}, curve(3, 4.5, 7, 7), tdNearer(QStringLiteral("secondaryContainer"), QStringLiteral("secondary")) });
        add({ QStringLiteral("onSecondary"), false, sec, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 10.0 : 100.0) : (s.isDark ? 20.0 : 100.0); }, {}, QStringLiteral("secondary"), {}, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("secondaryContainer"), true, sec, [](const DynamicScheme& s) {
            if (isMono(s)) return s.isDark ? 30.0 : 85.0;
            if (isFidelity(s)) return findDesiredChromaByTone(s.secondaryPalette.hue, s.secondaryPalette.chroma, s.isDark ? 30.0 : 90.0, !s.isDark);
            return s.isDark ? 30.0 : 90.0;
        }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdNearer(QStringLiteral("secondaryContainer"), QStringLiteral("secondary")) });
        add({ QStringLiteral("onSecondaryContainer"), false, sec, [this](const DynamicScheme& s) {
            if (isMono(s)) return s.isDark ? 90.0 : 10.0;
            if (isFidelity(s)) return foregroundTone(m_defs.at(QStringLiteral("secondaryContainer")).tone(s), 4.5);
            return s.isDark ? 90.0 : 30.0;
        }, {}, QStringLiteral("secondaryContainer"), {}, {}, curve(3, 4.5, 7, 11), {} });

        add({ QStringLiteral("tertiary"), true, ter, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 90.0 : 25.0) : (s.isDark ? 80.0 : 40.0); }, {}, {}, highestSurfaceName, {}, curve(3, 4.5, 7, 7), tdNearer(QStringLiteral("tertiaryContainer"), QStringLiteral("tertiary")) });
        add({ QStringLiteral("onTertiary"), false, ter, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 10.0 : 90.0) : (s.isDark ? 20.0 : 100.0); }, {}, QStringLiteral("tertiary"), {}, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("tertiaryContainer"), true, ter, [](const DynamicScheme& s) {
            if (isMono(s)) return s.isDark ? 60.0 : 49.0;
            if (isFidelity(s)) return fixIfDisliked(s.tertiaryPalette.getHct(s.sourceColorHct.tone)).tone;
            return s.isDark ? 30.0 : 90.0;
        }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdNearer(QStringLiteral("tertiaryContainer"), QStringLiteral("tertiary")) });
        add({ QStringLiteral("onTertiaryContainer"), false, ter, [this](const DynamicScheme& s) {
            if (isMono(s)) return s.isDark ? 0.0 : 100.0;
            if (isFidelity(s)) return foregroundTone(m_defs.at(QStringLiteral("tertiaryContainer")).tone(s), 4.5);
            return s.isDark ? 90.0 : 30.0;
        }, {}, QStringLiteral("tertiaryContainer"), {}, {}, curve(3, 4.5, 7, 11), {} });

        add({ QStringLiteral("error"), true, err, [](const DynamicScheme& s) { return s.isDark ? 80.0 : 40.0; }, {}, {}, highestSurfaceName, {}, curve(3, 4.5, 7, 7), tdNearer(QStringLiteral("errorContainer"), QStringLiteral("error")) });
        add({ QStringLiteral("onError"), false, err, [](const DynamicScheme& s) { return s.isDark ? 20.0 : 100.0; }, {}, QStringLiteral("error"), {}, {}, curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("errorContainer"), true, err, [](const DynamicScheme& s) { return s.isDark ? 30.0 : 90.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdNearer(QStringLiteral("errorContainer"), QStringLiteral("error")) });
        add({ QStringLiteral("onErrorContainer"), false, err, [](const DynamicScheme& s) { return isMono(s) ? (s.isDark ? 90.0 : 10.0) : (s.isDark ? 90.0 : 30.0); }, {}, QStringLiteral("errorContainer"), {}, {}, curve(3, 4.5, 7, 11), {} });

        add({ QStringLiteral("primaryFixed"), true, pri, [](const DynamicScheme& s) { return isMono(s) ? 40.0 : 90.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("primaryFixed"), QStringLiteral("primaryFixedDim")) });
        add({ QStringLiteral("primaryFixedDim"), true, pri, [](const DynamicScheme& s) { return isMono(s) ? 30.0 : 80.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("primaryFixed"), QStringLiteral("primaryFixedDim")) });
        add({ QStringLiteral("onPrimaryFixed"), false, pri, [](const DynamicScheme& s) { return isMono(s) ? 100.0 : 10.0; }, {}, QStringLiteral("primaryFixedDim"), {}, QStringLiteral("primaryFixed"), curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("onPrimaryFixedVariant"), false, pri, [](const DynamicScheme& s) { return isMono(s) ? 90.0 : 30.0; }, {}, QStringLiteral("primaryFixedDim"), {}, QStringLiteral("primaryFixed"), curve(3, 4.5, 7, 11), {} });

        add({ QStringLiteral("secondaryFixed"), true, sec, [](const DynamicScheme& s) { return isMono(s) ? 80.0 : 90.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("secondaryFixed"), QStringLiteral("secondaryFixedDim")) });
        add({ QStringLiteral("secondaryFixedDim"), true, sec, [](const DynamicScheme& s) { return isMono(s) ? 70.0 : 80.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("secondaryFixed"), QStringLiteral("secondaryFixedDim")) });
        add({ QStringLiteral("onSecondaryFixed"), false, sec, [](const DynamicScheme&) { return 10.0; }, {}, QStringLiteral("secondaryFixedDim"), {}, QStringLiteral("secondaryFixed"), curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("onSecondaryFixedVariant"), false, sec, [](const DynamicScheme& s) { return isMono(s) ? 25.0 : 30.0; }, {}, QStringLiteral("secondaryFixedDim"), {}, QStringLiteral("secondaryFixed"), curve(3, 4.5, 7, 11), {} });

        add({ QStringLiteral("tertiaryFixed"), true, ter, [](const DynamicScheme& s) { return isMono(s) ? 40.0 : 90.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("tertiaryFixed"), QStringLiteral("tertiaryFixedDim")) });
        add({ QStringLiteral("tertiaryFixedDim"), true, ter, [](const DynamicScheme& s) { return isMono(s) ? 30.0 : 80.0; }, {}, {}, highestSurfaceName, {}, curve(1, 1, 3, 4.5), tdFixed(QStringLiteral("tertiaryFixed"), QStringLiteral("tertiaryFixedDim")) });
        add({ QStringLiteral("onTertiaryFixed"), false, ter, [](const DynamicScheme& s) { return isMono(s) ? 100.0 : 10.0; }, {}, QStringLiteral("tertiaryFixedDim"), {}, QStringLiteral("tertiaryFixed"), curve(4.5, 7, 11, 21), {} });
        add({ QStringLiteral("onTertiaryFixedVariant"), false, ter, [](const DynamicScheme& s) { return isMono(s) ? 90.0 : 30.0; }, {}, QStringLiteral("tertiaryFixedDim"), {}, QStringLiteral("tertiaryFixed"), curve(3, 4.5, 7, 11), {} });
    }

    void apply2025Overrides() {
        auto pri = [](const DynamicScheme& s) -> const TonalPalette& { return s.primaryPalette; };
        auto sec = [](const DynamicScheme& s) -> const TonalPalette& { return s.secondaryPalette; };
        auto ter = [](const DynamicScheme& s) -> const TonalPalette& { return s.tertiaryPalette; };
        auto neu = [](const DynamicScheme& s) -> const TonalPalette& { return s.neutralPalette; };
        auto err = [](const DynamicScheme& s) -> const TonalPalette& { return s.errorPalette; };

        auto c25 = [](double dc) {
            return [=](const DynamicScheme&, ContrastCurve& c) {
                c = curveFor2025(dc);
                return true;
            };
        };

        auto neuVariantMult25 = [](const DynamicScheme& s) -> double {
            if (s.variant == M3Variant::Neutral) return 2.2;
            if (s.variant == M3Variant::TonalSpot) return 1.7;
            if (s.variant == M3Variant::Expressive) {
                return (Hct::isYellow(s.neutralPalette.hue) && s.isDark) ? 3.0
                                                                         : (Hct::isYellow(s.neutralPalette.hue) ? 2.3 : 1.6);
            }
            return 1.0;
        };

        auto surfTone = [](const DynamicScheme& s) -> double {
            if (s.isDark) return 4.0;
            if (Hct::isYellow(s.neutralPalette.hue)) return 99.0;
            return (s.variant == M3Variant::Vibrant) ? 97.0 : 98.0;
        };
        add({ QStringLiteral("surface"), true, neu, surfTone, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("background"), true, neu, surfTone, {}, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceDim"), true, neu,
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 4.0;
                if (Hct::isYellow(s.neutralPalette.hue)) return 90.0;
                return (s.variant == M3Variant::Vibrant) ? 85.0 : 87.0;
            },
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 1.0;
                if (s.variant == M3Variant::Neutral) return 2.5;
                if (s.variant == M3Variant::TonalSpot) return 1.7;
                if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 2.7 : 1.75;
                if (s.variant == M3Variant::Vibrant) return 1.36;
                return 1.0;
            }, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceBright"), true, neu,
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 18.0;
                if (Hct::isYellow(s.neutralPalette.hue)) return 99.0;
                return (s.variant == M3Variant::Vibrant) ? 97.0 : 98.0;
            },
            [](const DynamicScheme& s) -> double {
                if (!s.isDark) return 1.0;
                if (s.variant == M3Variant::Neutral) return 2.5;
                if (s.variant == M3Variant::TonalSpot) return 1.7;
                if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 2.7 : 1.75;
                if (s.variant == M3Variant::Vibrant) return 1.36;
                return 1.0;
            }, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceContainerLowest"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 0.0 : 100.0; }, {}, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceContainerLow"), true, neu,
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 6.0;
                if (Hct::isYellow(s.neutralPalette.hue)) return 98.0;
                return (s.variant == M3Variant::Vibrant) ? 95.0 : 96.0;
            },
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return 1.3;
                if (s.variant == M3Variant::TonalSpot) return 1.25;
                if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 1.3 : 1.15;
                if (s.variant == M3Variant::Vibrant) return 1.08;
                return 1.0;
            }, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceContainer"), true, neu,
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 9.0;
                if (Hct::isYellow(s.neutralPalette.hue)) return 96.0;
                return (s.variant == M3Variant::Vibrant) ? 92.0 : 94.0;
            },
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return 1.6;
                if (s.variant == M3Variant::TonalSpot) return 1.4;
                if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 1.6 : 1.3;
                if (s.variant == M3Variant::Vibrant) return 1.15;
                return 1.0;
            }, {}, {}, {}, {}, {} });

        add({ QStringLiteral("surfaceContainerHigh"), true, neu,
            [](const DynamicScheme& s) -> double {
                if (s.isDark) return 12.0;
                if (Hct::isYellow(s.neutralPalette.hue)) return 94.0;
                return (s.variant == M3Variant::Vibrant) ? 90.0 : 92.0;
            },
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return 1.9;
                if (s.variant == M3Variant::TonalSpot) return 1.5;
                if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 1.95 : 1.45;
                if (s.variant == M3Variant::Vibrant) return 1.22;
                return 1.0;
            }, {}, {}, {}, {}, {} });

        auto surfHighestTone = [](const DynamicScheme& s) -> double {
            if (s.isDark) return 15.0;
            if (Hct::isYellow(s.neutralPalette.hue)) return 92.0;
            return (s.variant == M3Variant::Vibrant) ? 88.0 : 90.0;
        };
        auto surfHighestMult = [](const DynamicScheme& s) -> double {
            if (s.variant == M3Variant::Neutral) return 2.2;
            if (s.variant == M3Variant::TonalSpot) return 1.7;
            if (s.variant == M3Variant::Expressive) return Hct::isYellow(s.neutralPalette.hue) ? 2.3 : 1.6;
            if (s.variant == M3Variant::Vibrant) return 1.29;
            return 1.0;
        };
        add({ QStringLiteral("surfaceContainerHighest"), true, neu, surfHighestTone, surfHighestMult, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceVariant"), true, neu, surfHighestTone, surfHighestMult, {}, {}, {}, {}, {} });

        auto onSurfTone = [this](const DynamicScheme& s) -> double {
            if (s.variant == M3Variant::Vibrant)
                return tMaxC(s.neutralPalette, 0.0, 100.0, 1.1);
            return getTone(highestSurfaceName(s), s);
        };
        auto onSurfCurve = [](const DynamicScheme& s, ContrastCurve& c) {
            c = curveFor2025(s.isDark ? 11.0 : 9.0);
            return true;
        };
        add({ QStringLiteral("onSurface"), false, neu, onSurfTone, neuVariantMult25, {}, highestSurfaceName, {}, onSurfCurve, {} });
        add({ QStringLiteral("onBackground"), false, neu, [this](const DynamicScheme& s) { return getTone(QStringLiteral("onSurface"), s); }, neuVariantMult25, {}, highestSurfaceName, {}, onSurfCurve, {} });

        add({ QStringLiteral("onSurfaceVariant"), false, neu, {}, neuVariantMult25, {}, highestSurfaceName, {},
            [](const DynamicScheme& s, ContrastCurve& c) { c = curveFor2025(s.isDark ? 6.0 : 4.5); return true; }, {} });
        add({ QStringLiteral("outline"), false, neu, {}, neuVariantMult25, {}, highestSurfaceName, {}, c25(3.0), {} });
        add({ QStringLiteral("outlineVariant"), false, neu, {}, neuVariantMult25, {}, highestSurfaceName, {}, c25(1.5), {} });

        add({ QStringLiteral("inverseSurface"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 98.0 : 4.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("inverseOnSurface"), false, neu, {}, {}, QStringLiteral("inverseSurface"), {}, {}, c25(7.0), {} });

        auto priTone = [](const DynamicScheme& s) -> double {
            if (s.variant == M3Variant::Neutral) return s.isDark ? 80.0 : 40.0;
            if (s.variant == M3Variant::TonalSpot) return s.isDark ? 80.0 : tMaxC(s.primaryPalette);
            if (s.variant == M3Variant::Expressive) {
                if (Hct::isYellow(s.primaryPalette.hue)) return tMaxC(s.primaryPalette, 0, 25);
                if (Hct::isCyan(s.primaryPalette.hue)) return tMaxC(s.primaryPalette, 0, 88);
                return tMaxC(s.primaryPalette, 0, 98);
            }
            return Hct::isCyan(s.primaryPalette.hue) ? tMaxC(s.primaryPalette, 0, 88) : tMaxC(s.primaryPalette, 0, 98);
        };
        auto tdPhoneFarther = [](const QString& a, const QString& b) {
            return [=](const DynamicScheme&, ToneDeltaPair& p) {
                p = { a, b, 5.0, TonePolarity::RelativeLighter, true, DeltaConstraint::Farther };
                return true;
            };
        };

        add({ QStringLiteral("primary"), true, pri, priTone, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("surfaceTint"), true, pri, priTone, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("onPrimary"), false, pri, {}, {}, QStringLiteral("primary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("primaryContainer"), true, pri,
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return s.isDark ? 30.0 : 90.0;
                if (s.variant == M3Variant::TonalSpot) return s.isDark ? tMinC(s.primaryPalette, 35, 93) : tMaxC(s.primaryPalette, 0, 90);
                if (s.variant == M3Variant::Expressive) {
                    if (s.isDark) return tMaxC(s.primaryPalette, 30, 93);
                    return Hct::isCyan(s.primaryPalette.hue) ? tMaxC(s.primaryPalette, 78, 88) : tMaxC(s.primaryPalette, 78, 90);
                }
                if (s.isDark) return tMinC(s.primaryPalette, 66, 93);
                return Hct::isCyan(s.primaryPalette.hue) ? tMaxC(s.primaryPalette, 66, 88) : tMaxC(s.primaryPalette, 66, 93);
            }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("onPrimaryContainer"), false, pri, {}, {}, QStringLiteral("primaryContainer"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("inversePrimary"), false, pri, [](const DynamicScheme& s) { return tMaxC(s.primaryPalette); }, {}, QStringLiteral("inverseSurface"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("primaryFixed"), true, pri, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("primaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("primaryFixedDim"), true, pri, [this](const DynamicScheme& s) { return getTone(QStringLiteral("primaryFixed"), s); }, {}, {}, {}, {}, {},
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("primaryFixedDim"), QStringLiteral("primaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        add({ QStringLiteral("onPrimaryFixed"), false, pri, {}, {}, QStringLiteral("primaryFixedDim"), {}, {}, c25(7.0), {} });
        add({ QStringLiteral("onPrimaryFixedVariant"), false, pri, {}, {}, QStringLiteral("primaryFixedDim"), {}, {}, c25(4.5), {} });

        add({ QStringLiteral("secondary"), true, sec,
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return s.isDark ? tMinC(s.secondaryPalette, 0, 98) : tMaxC(s.secondaryPalette);
                if (s.variant == M3Variant::Vibrant) return s.isDark ? tMaxC(s.secondaryPalette, 0, 90) : tMaxC(s.secondaryPalette, 0, 98);
                return s.isDark ? 80.0 : tMaxC(s.secondaryPalette);
            }, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("secondaryContainer"), QStringLiteral("secondary")) });
        add({ QStringLiteral("onSecondary"), false, sec, {}, {}, QStringLiteral("secondary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("secondaryContainer"), true, sec,
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Vibrant) return s.isDark ? tMinC(s.secondaryPalette, 30, 40) : tMaxC(s.secondaryPalette, 84, 90);
                if (s.variant == M3Variant::Expressive) return s.isDark ? 15.0 : tMaxC(s.secondaryPalette, 90, 95);
                return s.isDark ? 25.0 : 90.0;
            }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("onSecondaryContainer"), false, sec, {}, {}, QStringLiteral("secondaryContainer"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("secondaryFixed"), true, sec, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("secondaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("secondaryFixedDim"), true, sec, [this](const DynamicScheme& s) { return getTone(QStringLiteral("secondaryFixed"), s); }, {}, {}, {}, {}, {},
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("secondaryFixedDim"), QStringLiteral("secondaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        add({ QStringLiteral("onSecondaryFixed"), false, sec, {}, {}, QStringLiteral("secondaryFixedDim"), {}, {}, c25(7.0), {} });
        add({ QStringLiteral("onSecondaryFixedVariant"), false, sec, {}, {}, QStringLiteral("secondaryFixedDim"), {}, {}, c25(4.5), {} });

        add({ QStringLiteral("tertiary"), true, ter,
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Expressive || s.variant == M3Variant::Vibrant) {
                    if (Hct::isCyan(s.tertiaryPalette.hue)) return tMaxC(s.tertiaryPalette, 0, 88);
                    return s.isDark ? tMaxC(s.tertiaryPalette, 0, 98) : tMaxC(s.tertiaryPalette, 0, 100);
                }
                return s.isDark ? tMaxC(s.tertiaryPalette, 0, 98) : tMaxC(s.tertiaryPalette);
            }, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("tertiaryContainer"), QStringLiteral("tertiary")) });
        add({ QStringLiteral("onTertiary"), false, ter, {}, {}, QStringLiteral("tertiary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("tertiaryContainer"), true, ter,
            [](const DynamicScheme& s) -> double {
                if (s.variant == M3Variant::Neutral) return s.isDark ? tMaxC(s.tertiaryPalette, 0, 93) : tMaxC(s.tertiaryPalette, 0, 96);
                if (s.variant == M3Variant::TonalSpot) return s.isDark ? tMaxC(s.tertiaryPalette, 0, 93) : tMaxC(s.tertiaryPalette, 0, 100);
                if (s.variant == M3Variant::Expressive) {
                    if (Hct::isCyan(s.tertiaryPalette.hue)) return tMaxC(s.tertiaryPalette, 75, 88);
                    return s.isDark ? tMaxC(s.tertiaryPalette, 75, 93) : tMaxC(s.tertiaryPalette, 75, 100);
                }
                return s.isDark ? tMaxC(s.tertiaryPalette, 0, 93) : tMaxC(s.tertiaryPalette, 72, 100);
            }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("onTertiaryContainer"), false, ter, {}, {}, QStringLiteral("tertiaryContainer"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("tertiaryFixed"), true, ter, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("tertiaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("tertiaryFixedDim"), true, ter, [this](const DynamicScheme& s) { return getTone(QStringLiteral("tertiaryFixed"), s); }, {}, {}, {}, {}, {},
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("tertiaryFixedDim"), QStringLiteral("tertiaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        add({ QStringLiteral("onTertiaryFixed"), false, ter, {}, {}, QStringLiteral("tertiaryFixedDim"), {}, {}, c25(7.0), {} });
        add({ QStringLiteral("onTertiaryFixedVariant"), false, ter, {}, {}, QStringLiteral("tertiaryFixedDim"), {}, {}, c25(4.5), {} });

        add({ QStringLiteral("error"), true, err, [](const DynamicScheme& s) { return s.isDark ? tMinC(s.errorPalette, 0, 98) : tMaxC(s.errorPalette); }, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("errorContainer"), QStringLiteral("error")) });
        add({ QStringLiteral("onError"), false, err, {}, {}, QStringLiteral("error"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("errorContainer"), true, err, [](const DynamicScheme& s) { return s.isDark ? tMinC(s.errorPalette, 30, 93) : tMaxC(s.errorPalette, 0, 90); }, {}, {}, highestSurfaceName, {}, {}, {} });
        add({ QStringLiteral("onErrorContainer"), false, err, {}, {}, QStringLiteral("errorContainer"), {}, {}, c25(4.5), {} });
    }

    void apply2026Overrides() {
        auto pri = [](const DynamicScheme& s) -> const TonalPalette& { return s.primaryPalette; };
        auto sec = [](const DynamicScheme& s) -> const TonalPalette& { return s.secondaryPalette; };
        auto ter = [](const DynamicScheme& s) -> const TonalPalette& { return s.tertiaryPalette; };
        auto neu = [](const DynamicScheme& s) -> const TonalPalette& { return s.neutralPalette; };
        auto err = [](const DynamicScheme& s) -> const TonalPalette& { return s.errorPalette; };

        auto c25 = [](double dc) {
            return [=](const DynamicScheme&, ContrastCurve& c) {
                c = curveFor2025(dc);
                return true;
            };
        };
        auto c25IfPos = [](double dc) {
            return [=](const DynamicScheme& s, ContrastCurve& c) {
                if (s.contrastLevel > 0.0) {
                    c = curveFor2025(dc);
                    return true;
                }
                return false;
            };
        };
        auto tdPhoneFarther = [](const QString& a, const QString& b) {
            return [=](const DynamicScheme&, ToneDeltaPair& p) {
                p = { a, b, 5.0, TonePolarity::RelativeLighter, true, DeltaConstraint::Farther };
                return true;
            };
        };
        auto mult17 = [](const DynamicScheme&) -> double { return 1.7; };

        add({ QStringLiteral("surface"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 4.0 : 98.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("background"), true, neu, [](const DynamicScheme& s) { return s.isDark ? 4.0 : 98.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceDim"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 4.0 : 87.0; },
            [](const DynamicScheme& s) { return s.isDark ? 1.0 : 1.7; }, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceBright"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 18.0 : 98.0; },
            [](const DynamicScheme& s) { return s.isDark ? 1.7 : 1.0; }, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerLowest"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 0.0 : 100.0; }, {}, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerLow"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 6.0 : 96.0; },
            [](const DynamicScheme&) { return 1.25; }, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainer"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 9.0 : 94.0; },
            [](const DynamicScheme&) { return 1.4; }, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerHigh"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 12.0 : 92.0; },
            [](const DynamicScheme&) { return 1.5; }, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceContainerHighest"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 15.0 : 90.0; }, mult17, {}, {}, {}, {}, {} });
        add({ QStringLiteral("surfaceVariant"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 15.0 : 90.0; }, mult17, {}, {}, {}, {}, {} });

        auto onSurfCurve = [](const DynamicScheme& s, ContrastCurve& c) {
            c = curveFor2025(s.isDark ? 11.0 : 9.0);
            return true;
        };
        add({ QStringLiteral("onSurface"), false, neu, {}, mult17, {}, highestSurfaceName, {}, onSurfCurve, {} });
        add({ QStringLiteral("onBackground"), false, neu, [this](const DynamicScheme& s) { return getTone(QStringLiteral("onSurface"), s); }, mult17, {}, highestSurfaceName, {}, onSurfCurve, {} });
        add({ QStringLiteral("onSurfaceVariant"), false, neu, {}, mult17, {}, highestSurfaceName, {},
            [](const DynamicScheme& s, ContrastCurve& c) { c = curveFor2025(s.isDark ? 6.0 : 4.5); return true; }, {} });
        add({ QStringLiteral("outline"), false, neu, {}, mult17, {}, highestSurfaceName, {}, c25(3.0), {} });
        add({ QStringLiteral("outlineVariant"), false, neu, {}, mult17, {}, highestSurfaceName, {}, c25(1.5), {} });

        add({ QStringLiteral("inverseSurface"), true, neu,
            [](const DynamicScheme& s) { return s.isDark ? 98.0 : 4.0; }, mult17, {}, {}, {}, {}, {} });
        add({ QStringLiteral("inverseOnSurface"), false, neu, {}, {}, QStringLiteral("inverseSurface"), {}, {}, c25(7.0), {} });

        auto priTone = [](const DynamicScheme& s) -> double {
            if (s.sourceColorHct.chroma <= 12.0)
                return s.isDark ? 80.0 : 40.0;
            return s.sourceColorHct.tone;
        };
        add({ QStringLiteral("primary"), true, pri, priTone, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("surfaceTint"), true, pri, priTone, {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("primaryContainer"), QStringLiteral("primary")) });
        add({ QStringLiteral("onPrimary"), false, pri, {}, {}, QStringLiteral("primary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("primaryContainer"), true, pri,
            [](const DynamicScheme& s) -> double {
                if (!s.isDark && s.sourceColorHct.chroma <= 12.0)
                    return 90.0;
                if (s.sourceColorHct.tone > 55.0)
                    return clampDouble(61.0, 90.0, s.sourceColorHct.tone);
                return clampDouble(30.0, 49.0, s.sourceColorHct.tone);
            }, {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("onPrimaryContainer"), false, pri, {}, {}, QStringLiteral("primaryContainer"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("primaryFixed"), true, pri, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("primaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("primaryFixedDim"), true, pri, [this](const DynamicScheme& s) { return getTone(QStringLiteral("primaryFixed"), s); },
            {}, {}, highestSurfaceName, {}, c25IfPos(1.5),
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("primaryFixedDim"), QStringLiteral("primaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        auto priFixedBg = [this](const DynamicScheme& s) {
            return getTone(QStringLiteral("primaryFixed"), s) > 57.0
                ? QStringLiteral("primaryFixedDim") : QStringLiteral("primaryFixed");
        };
        add({ QStringLiteral("onPrimaryFixed"), false, pri, {}, {}, {}, priFixedBg, {}, c25(7.0), {} });
        add({ QStringLiteral("onPrimaryFixedVariant"), false, pri, {}, {}, {}, priFixedBg, {}, c25(4.5), {} });

        add({ QStringLiteral("secondary"), true, sec,
            [](const DynamicScheme& s) { return s.isDark ? tMinC(s.secondaryPalette) : tMaxC(s.secondaryPalette); },
            {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("secondaryContainer"), QStringLiteral("secondary")) });
        add({ QStringLiteral("onSecondary"), false, sec, {}, {}, QStringLiteral("secondary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("secondaryContainer"), true, sec,
            [](const DynamicScheme& s) { return s.isDark ? tMinC(s.secondaryPalette, 20.0, 49.0) : tMaxC(s.secondaryPalette, 61.0, 90.0); },
            {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("onSecondaryContainer"), false, sec, {}, {}, QStringLiteral("secondaryContainer"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("secondaryFixed"), true, sec, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("secondaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("secondaryFixedDim"), true, sec, [this](const DynamicScheme& s) { return getTone(QStringLiteral("secondaryFixed"), s); },
            {}, {}, highestSurfaceName, {}, c25IfPos(1.5),
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("secondaryFixedDim"), QStringLiteral("secondaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        auto secFixedBg = [this](const DynamicScheme& s) {
            return getTone(QStringLiteral("secondaryFixed"), s) > 57.0
                ? QStringLiteral("secondaryFixedDim") : QStringLiteral("secondaryFixed");
        };
        add({ QStringLiteral("onSecondaryFixed"), false, sec, {}, {}, {}, secFixedBg, {}, c25(7.0), {} });
        add({ QStringLiteral("onSecondaryFixedVariant"), false, sec, {}, {}, {}, secFixedBg, {}, c25(4.5), {} });

        add({ QStringLiteral("tertiary"), true, ter,
            [](const DynamicScheme& s) { return s.sourceColorHct.tone; },
            {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("tertiaryContainer"), QStringLiteral("tertiary")) });
        add({ QStringLiteral("onTertiary"), false, ter, {}, {}, QStringLiteral("tertiary"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("tertiaryContainer"), true, ter,
            [](const DynamicScheme& s) {
                return s.sourceColorHct.tone > 55.0
                    ? clampDouble(61.0, 90.0, s.sourceColorHct.tone)
                    : clampDouble(20.0, 49.0, s.sourceColorHct.tone);
            }, {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("onTertiaryContainer"), false, ter, {}, {}, QStringLiteral("tertiaryContainer"), {}, {}, c25(6.0), {} });

        add({ QStringLiteral("tertiaryFixed"), true, ter, [this](const DynamicScheme& s) {
            DynamicScheme lightCopy = s;
            lightCopy.isDark = false;
            lightCopy.contrastLevel = 0.0;
            return getTone(QStringLiteral("tertiaryContainer"), lightCopy);
        }, {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("tertiaryFixedDim"), true, ter, [this](const DynamicScheme& s) { return getTone(QStringLiteral("tertiaryFixed"), s); },
            {}, {}, highestSurfaceName, {}, c25IfPos(1.5),
            [](const DynamicScheme&, ToneDeltaPair& p) {
                p = { QStringLiteral("tertiaryFixedDim"), QStringLiteral("tertiaryFixed"), 5.0, TonePolarity::Darker, true, DeltaConstraint::Exact };
                return true;
            } });
        auto terFixedBg = [this](const DynamicScheme& s) {
            return getTone(QStringLiteral("tertiaryFixed"), s) > 57.0
                ? QStringLiteral("tertiaryFixedDim") : QStringLiteral("tertiaryFixed");
        };
        add({ QStringLiteral("onTertiaryFixed"), false, ter, {}, {}, {}, terFixedBg, {}, c25(7.0), {} });
        add({ QStringLiteral("onTertiaryFixedVariant"), false, ter, {}, {}, {}, terFixedBg, {}, c25(4.5), {} });

        add({ QStringLiteral("error"), true, err,
            [](const DynamicScheme& s) { return tMaxC(s.errorPalette); },
            {}, {}, highestSurfaceName, {}, c25(4.5), tdPhoneFarther(QStringLiteral("errorContainer"), QStringLiteral("error")) });
        add({ QStringLiteral("onError"), false, err, {}, {}, QStringLiteral("error"), {}, {}, c25(6.0), {} });
        add({ QStringLiteral("errorContainer"), true, err,
            [](const DynamicScheme& s) { return s.isDark ? tMinC(s.errorPalette) : tMaxC(s.errorPalette); },
            {}, {}, highestSurfaceName, {}, c25IfPos(1.5), {} });
        add({ QStringLiteral("onErrorContainer"), false, err, {}, {}, QStringLiteral("errorContainer"), {}, {}, c25(6.0), {} });
    }

    SpecVersion m_spec = SpecVersion::Spec2025;
    bool m_is2025Plus = true;
    std::map<QString, DynamicColorDef> m_defs;
};

Hct caelestiaDarken(const Hct& c, double amount) {
    const double diff = c.tone * amount;
    return Hct::fromHct(c.hue, c.chroma - diff / 5.0, c.tone - diff);
}

Hct caelestiaLighten(const Hct& c, double amount) {
    const double diff = (100.0 - c.tone) * amount;
    return Hct::fromHct(c.hue, c.chroma + diff / 5.0, c.tone + diff);
}

QColor colorFromArgb(uint32_t argb) {
    return QColor(redFromArgb(argb), greenFromArgb(argb), blueFromArgb(argb));
}

} // namespace

M3Variant parseM3Variant(const QString& name) {
    const QString k = name.trimmed().toLower();
    if (k == QLatin1String("neutral")) return M3Variant::Neutral;
    if (k == QLatin1String("vibrant")) return M3Variant::Vibrant;
    if (k == QLatin1String("expressive")) return M3Variant::Expressive;
    if (k == QLatin1String("rainbow")) return M3Variant::Rainbow;
    if (k == QLatin1String("fruitsalad") || k == QLatin1String("fruit_salad")) return M3Variant::FruitSalad;
    if (k == QLatin1String("monochrome")) return M3Variant::Monochrome;
    if (k == QLatin1String("fidelity")) return M3Variant::Fidelity;
    if (k == QLatin1String("content")) return M3Variant::Content;
    if (k == QLatin1String("cmf")) return M3Variant::Cmf;
    return M3Variant::TonalSpot;
}

QString normalizeM3VariantName(const QString& name) {
    switch (parseM3Variant(name)) {
    case M3Variant::TonalSpot: return QStringLiteral("tonalspot");
    case M3Variant::Neutral: return QStringLiteral("neutral");
    case M3Variant::Vibrant: return QStringLiteral("vibrant");
    case M3Variant::Expressive: return QStringLiteral("expressive");
    case M3Variant::Rainbow: return QStringLiteral("rainbow");
    case M3Variant::FruitSalad: return QStringLiteral("fruitsalad");
    case M3Variant::Monochrome: return QStringLiteral("monochrome");
    case M3Variant::Fidelity: return QStringLiteral("fidelity");
    case M3Variant::Content: return QStringLiteral("content");
    case M3Variant::Cmf: return QStringLiteral("cmf");
    }
    return QStringLiteral("tonalspot");
}

QStringList allM3VariantNames() {
    return {
        QStringLiteral("tonalspot"),
        QStringLiteral("neutral"),
        QStringLiteral("vibrant"),
        QStringLiteral("expressive"),
        QStringLiteral("rainbow"),
        QStringLiteral("fruitsalad"),
        QStringLiteral("monochrome"),
        QStringLiteral("fidelity"),
        QStringLiteral("content"),
        QStringLiteral("cmf"),
    };
}

double parseM3ContrastLevel(const QString& name) {
    const QString k = name.trimmed().toLower();
    if (k == QLatin1String("reduced")) return -1.0;
    if (k == QLatin1String("medium")) return 0.5;
    if (k == QLatin1String("high")) return 1.0;
    return 0.0;
}

QString normalizeM3ContrastName(const QString& name) {
    const QString k = name.trimmed().toLower();
    if (k == QLatin1String("reduced")) return QStringLiteral("reduced");
    if (k == QLatin1String("medium")) return QStringLiteral("medium");
    if (k == QLatin1String("high")) return QStringLiteral("high");
    return QStringLiteral("standard");
}

QStringList allM3ContrastNames() {
    return {
        QStringLiteral("reduced"),
        QStringLiteral("standard"),
        QStringLiteral("medium"),
        QStringLiteral("high"),
    };
}

M3SchemeColors generateM3Scheme(uint32_t seedArgb, bool isDark, M3Variant variant,
    double contrastLevel, bool hardFlavour, bool caelestiaLegacy) {
    const Hct seedHct = Hct::fromInt(seedArgb | 0xFF000000u);
    const DynamicScheme scheme = DynamicScheme::create(seedHct, isDark, variant, contrastLevel);

    static SpecEvaluator eval2026(SpecVersion::Spec2026);
    static SpecEvaluator eval2025(SpecVersion::Spec2025);
    static SpecEvaluator eval2021(SpecVersion::Spec2021);
    SpecEvaluator& eval = (scheme.spec == SpecVersion::Spec2026)
        ? eval2026
        : ((scheme.spec == SpecVersion::Spec2025) ? eval2025 : eval2021);

    std::map<QString, Hct> hcts;
    for (const QString& name : eval.roleNames())
        hcts.emplace(name, eval.getHct(name, scheme));

    if (caelestiaLegacy) {
        if (variant == M3Variant::Neutral) {
            for (auto& [_, c] : hcts)
                c = Hct::fromHct(c.hue, c.chroma - 15.0, c.tone);
        }

        if (hardFlavour) {
            for (auto& [k, c] : hcts) {
                if (k == QLatin1String("background") || k.startsWith(QLatin1String("surface")))
                    c = isDark ? caelestiaDarken(c, 0.8) : caelestiaLighten(c, 0.4);
            }
        }
    }

    M3SchemeColors out;
    out.roles.reserve(static_cast<qsizetype>(hcts.size() + 4));
    for (const auto& [k, c] : hcts)
        out.roles.insert(k, colorFromArgb(c.argb));

    if (isDark) {
        out.roles.insert(QStringLiteral("success"), QColor(QStringLiteral("#B5CCBA")));
        out.roles.insert(QStringLiteral("onSuccess"), QColor(QStringLiteral("#213528")));
        out.roles.insert(QStringLiteral("successContainer"), QColor(QStringLiteral("#374B3E")));
        out.roles.insert(QStringLiteral("onSuccessContainer"), QColor(QStringLiteral("#D1E9D6")));
    } else {
        out.roles.insert(QStringLiteral("success"), QColor(QStringLiteral("#4F6354")));
        out.roles.insert(QStringLiteral("onSuccess"), QColor(QStringLiteral("#FFFFFF")));
        out.roles.insert(QStringLiteral("successContainer"), QColor(QStringLiteral("#D1E8D5")));
        out.roles.insert(QStringLiteral("onSuccessContainer"), QColor(QStringLiteral("#0C1F13")));
    }

    return out;
}

FolderColors deriveFolderColors(const QColor& accent, bool isLight) {
    Q_UNUSED(isLight);
    const uint32_t argb = accent.isValid()
        ? static_cast<uint32_t>(accent.rgba() | 0xFF000000u)
        : 0xFF4285F4u;
    const Hct hct = Hct::fromInt(argb);
    const double chroma = (hct.chroma <= 1.0) ? 0.0 : clampDouble(0.0, 48.0, hct.chroma * 1.15);
    const TonalPalette pal = TonalPalette::fromHueAndChroma(hct.hue, chroma);
    const QColor front = colorFromArgb(pal.getHct(80.0).argb | 0xFF000000u);
    const QColor back = colorFromArgb(pal.getHct(60.0).argb | 0xFF000000u);
    const QColor glyph = colorFromArgb(pal.getHct(20.0).argb | 0xFF000000u);
    return { front, back, glyph };
}

} // namespace nest::theme
