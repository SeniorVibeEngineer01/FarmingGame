#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <istream>
#include <limits>
#include <numbers>
#include <ostream>
#include <string>

struct Daylight {
    // Ground displacement per unit of height, in projected world coordinates.
    SDL_FPoint cast{.134f,.38f};
    float strength=1, night=0, warmth=0;
    float west=0; // Solar direction even at the horizon where shadows fade.
};

class DayCycle {
public:
    static constexpr double period=12*60;
    double secondsOfDay() const { return seconds; }
    double hour() const { return seconds*24/period; }

    void advance(double dt) {
        if (dt>0 && std::isfinite(dt)) seconds=std::fmod(seconds+dt,period);
    }

    Daylight light() const {
        const double angle=(seconds/period-.5)*2*std::numbers::pi;
        const float altitude=float(std::cos(angle)), west=float(std::sin(angle));
        const auto smooth=[](float a,float b,float value) {
            const float t=std::clamp((value-a)/(b-a),0.f,1.f);
            return t*t*(3-2*t);
        };
        // At the horizon the two sources fade separately. No shadow flips
        // across the ground while the sun sets and the moon takes over.
        const float sun=smooth(-.04f,.25f,altitude);
        const float moon=1-smooth(-.36f,.02f,altitude);
        const float night=1-smooth(-.42f,.31f,altitude);
        const float gold=smooth(-.32f,.12f,altitude)*(1-smooth(.12f,.78f,altitude));
        const float reach=1.38f-.80f*std::abs(altitude);
        const float east=(.134f*altitude-west*reach)*(sun-.65f*moon);
        return {{east,.38f+.21f*(1-std::abs(altitude))},sun+.33f*moon,night,gold,west};
    }

    void write(std::ostream& out) const {
        const auto precision=out.precision(std::numeric_limits<double>::max_digits10);
        out<<"DAY1 "<<seconds<<'\n';
        out.precision(precision);
    }

    bool read(std::istream& in) {
        // Old villages end here or continue directly with WOODLAND1.
        if (in.eof() || (in>>std::ws).eof() || in.peek()!='D') return !in.bad();
        std::string tag;
        double value;
        if (!(in>>tag>>value) || tag!="DAY1" || !(value>=0 && value<period)) return false;
        seconds=value;
        return true;
    }

private:
    double seconds=period*.5;
};
