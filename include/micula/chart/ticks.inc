// Tick positions are data values. Align time ticks to UTC boundaries, including
// variable-length months, so labels don't drift as the plot scrolls.
inline std::vector<double> ChartAxis::Ticks(ChartRange visible, float span, float spacing) const {
    std::vector<double> result;
    if (!visible.Fixed() || !(span > 0)) return result;
    if (!categories.empty()) {
        for (size_t i = 0; i < categories.size(); ++i)
            if (double(i) >= visible.min && double(i) <= visible.max) result.push_back(double(i));
        return result;
    }
    if (!autoTicks) {
        if (divisions > 0 && divisions <= span)
            for (int i = 0; i <= divisions; ++i) result.push_back(visible.At(double(i)/divisions));
        return result;
    }
    const double slots = std::clamp(std::floor(double(span)/(std::max)(1.f, spacing)), 1., 512.);
    const auto nice = [](double raw) {
        const double base = std::pow(10., std::floor(std::log10(raw)));
        for (double n : {1., 2., 5.}) if (base*n >= raw) return base*n;
        return 10*base;
    };
    const bool log = visible.logarithmic;
    const double lo = log ? std::log10(visible.min) : visible.min;
    const double hi = log ? std::log10(visible.max) : visible.max;
    const double raw = (hi-lo)/slots;
    double step = nice(raw);
    if (!log && time != ChartTime::None && lo >= 0 && hi < 32503680000.) {
        constexpr double day = 86400;
        if (raw > 14*day) {
            const auto seconds = static_cast<std::time_t>(lo);
            std::tm date{};
            if (gmtime_s(&date, &seconds)) return result;
            int stride = raw <= 31*day ? 1 : raw <= 93*day ? 3 : raw <= 186*day ? 6 :
                         12*int(nice((std::max)(1., raw/(366*day))));
            int month = (date.tm_year + 1900)*12 + date.tm_mon;
            month -= month % stride;
            for (; month < 3000*12; month += stride) {
                if (month < 1970*12) continue;
                std::tm first{};
                first.tm_year = month/12 - 1900;
                first.tm_mon = month%12;
                first.tm_mday = 1;
                const auto stamp = double(_mkgmtime64(&first));
                if (stamp > hi) break;
                if (stamp >= lo) result.push_back(stamp);
            }
            return result;
        }
        for (double s : {1., 2., 5., 10., 15., 30., 60., 120., 300., 600., 900., 1800.,
                         3600., 7200., 10800., 21600., 43200., day, 2*day, 7*day, 14*day}) {
            if (s >= raw && (time != ChartTime::UtcDate || s >= day)) { step = s; break; }
        }
    }
    if (!(step > 0 && std::isfinite(step))) return result;
    const double start = std::ceil(lo/step);
    for (int i = 0; i <= 513; ++i) {
        const double t = (start+i)*step;
        if (t > hi) break;
        const double v = log ? std::pow(10., t) : t;
        if (v >= visible.min && v <= visible.max && (result.empty() || v > result.back()))
            result.push_back(v == 0 ? 0 : v);
    }
    return result;
}
