#pragma once
/*  Escapement (Tonkori Miniatures, Build 64): a double pendulum moves two resonant filters. The DSP, in 64-bit float,
    with no JUCE.

    The pendulum: two equal masses on two equal light arms, swinging under g = 9.80665 m/s^2 (the standard gravity),
    integrated with fourth-order Runge-Kutta 4,000 times a second from the full equations of motion (Lagrange's, for
    a double pendulum; no small-angle approximation). Its energy is that of the swing, kinetic and potential.
    - Length is the swing's length: each arm is (2 - sqrt 2) = 0.586 of it, so a gentle swing (the slow normal mode,
      the lower arm sqrt 2 times the upper's angle) takes 2 pi sqrt (Length / g): 2.006 s for 1 m. Lock (under the
      lid) sets the length from the tempo instead, so a swing takes one beat, two, or a bar.
    - Push is the swing's energy: the arms are started at rest on the slow mode's shape, the upper arm out by up to
      172 degrees. Gently, the swing is steady and repeats; hard, the motion is chaotic and never repeats, but it is
      the same every time from the same start (the serial sets the start: each arm within 3 % of where Push puts it).
    - Friction slows both arms (a torque against each one's speed); an escapement on the upper arm gives back what
      friction takes, keeping the energy at Push's. With no friction it does nothing, and the energy is the
      integrator's alone: constant within 0.1 % over a minute.
    - Each arm's angle moves one filter (a resonant bandpass, Q from Resonance under the lid): the upper's centre is
      400 Hz x 2^(2.5 sin theta1), 70 Hz to 2.3 kHz; the lower's 1,600 Hz x 2^(2 sin theta2), 400 Hz to 6.4 kHz.
      Depth blends the two filters' sum with the input (zero: the input itself).
    - Nudge, held, pushes the lower arm along its swing (8 rad/s^2); let go and the push stops at once. The swing it
      caused carries on, and with friction the escapement settles it back to Push's energy.

    Where it stops being a simulation: the arms are massless and the joints frictionless apart from Friction's own
    term; the escapement is a smooth torque, not a ratchet. */

#include "MiniatureCore.h"

namespace tonkori::fx::escapement
{
    using namespace tonkori::fx::mini;

    constexpr double gravity = 9.80665;
    constexpr double armShare = 0.5857864376269049;   // 2 - sqrt 2
    constexpr double stepHz = 4000.0;
    constexpr double maxAngle = 3.0;                   // rad, the upper arm's start at full Push
    inline double periodOf (double length) { return twoPi * std::sqrt (length / gravity); }
    inline double lengthFor (double period) { return gravity * (period / twoPi) * (period / twoPi); }
    inline double centre1 (double theta1) { return 400.0 * std::pow (2.0, 2.5 * std::sin (theta1)); }
    inline double centre2 (double theta2) { return 1600.0 * std::pow (2.0, 2.0 * std::sin (theta2)); }

    struct State { double t1 = 0, t2 = 0, w1 = 0, w2 = 0; };

    /** The pendulum: unit masses, arms of length l each. */
    struct Pendulum
    {
        double l = armShare;
        double friction = 0.0;        // 1/s
        double targetEnergy = 0.0;    // above the lowest, J per kg
        double nudge = 0.0;           // rad/s^2 on the lower arm
        State s;

        /** Energy above the pendulum hanging still. */
        double energy (const State& q) const
        {
            const double d = q.t1 - q.t2;
            const double T = 0.5 * 2.0 * l * l * q.w1 * q.w1 + 0.5 * l * l * q.w2 * q.w2 + l * l * q.w1 * q.w2 * std::cos (d);
            const double V = -2.0 * gravity * l * std::cos (q.t1) - gravity * l * std::cos (q.t2);
            return T + V + 3.0 * gravity * l;
        }
        double energy() const { return energy (s); }

        State derivative (const State& q) const
        {
            const double d = q.t1 - q.t2, sd = std::sin (d), cd = std::cos (d);
            const double den = 3.0 - std::cos (2.0 * d);           // 2 m1 + m2 - m2 cos 2d, with m1 = m2 = 1
            double a1 = (-gravity * 3.0 * std::sin (q.t1) - gravity * std::sin (q.t1 - 2.0 * q.t2) - 2.0 * sd * (q.w2 * q.w2 * l + q.w1 * q.w1 * l * cd)) / (l * den);
            double a2 = (2.0 * sd * (q.w1 * q.w1 * l * 2.0 + gravity * 2.0 * std::cos (q.t1) + q.w2 * q.w2 * l * cd)) / (l * den);
            // friction, and the escapement giving back what it takes (on the upper arm)
            if (friction > 0.0 || targetEnergy > 0.0)
            {
                a1 -= friction * q.w1;
                a2 -= friction * q.w2;
                const double e = energy (q);
                const double gap = targetEnergy - e;
                const bool act = friction > 0.0 ? true : std::abs (gap) > 0.01 * std::max (targetEnergy, 1e-9);
                if (act && targetEnergy > 0.0)
                {
                    const double strength = std::max (friction, 0.05);
                    const double dir = q.w1 >= 0.0 ? 1.0 : -1.0;
                    a1 += strength * std::clamp (gap / (gravity * l), -4.0, 4.0) * dir * (1.0 + std::abs (q.w1));
                }
            }
            if (nudge != 0.0) a2 += nudge * (q.w2 >= 0.0 ? 1.0 : -1.0);
            return { q.w1, q.w2, a1, a2 };
        }

        void step (double h)
        {
            auto add = [] (const State& a, const State& b, double k) { return State { a.t1 + k * b.t1, a.t2 + k * b.t2, a.w1 + k * b.w1, a.w2 + k * b.w2 }; };
            const State k1 = derivative (s);
            const State k2 = derivative (add (s, k1, 0.5 * h));
            const State k3 = derivative (add (s, k2, 0.5 * h));
            const State k4 = derivative (add (s, k3, h));
            s.t1 += h / 6.0 * (k1.t1 + 2 * k2.t1 + 2 * k3.t1 + k4.t1);
            s.t2 += h / 6.0 * (k1.t2 + 2 * k2.t2 + 2 * k3.t2 + k4.t2);
            s.w1 += h / 6.0 * (k1.w1 + 2 * k2.w1 + 2 * k3.w1 + k4.w1);
            s.w2 += h / 6.0 * (k1.w2 + 2 * k2.w2 + 2 * k3.w2 + k4.w2);
        }
    };

    struct Controls
    {
        double length = 1.0;      // m (the swing's)
        double push = 0.3;        // 0..1
        double friction = 0.0;    // 0..1
        double depth = 0.5;       // 0..1
        double q = 6.0;
        bool nudge = false;
        std::array<double, 2> start { 1.0, 1.0 };   // the serial's tolerances (each arm's start, x the push)
        int solo = -1;            // the self-test listens to one filter
    };

    class Engine
    {
    public:
        void prepare (double r)
        {
            rate = r;
            reset();
        }
        void reset()
        {
            for (auto& f : filt) for (auto& x : f) x.reset();
            started = false;
            frac = 0.0;
            prevState = pend.s = {};
        }
        void setControls (const Controls& c) { ctl = c; }

        /** Where the arms start for a Push and the serial's offsets: at rest on the slow mode's shape. */
        static State startFor (double push, std::array<double, 2> k)
        {
            const double a = maxAngle * std::clamp (push, 0.0, 1.0);
            const double t1 = a * k[0];
            const double t2 = std::clamp (std::sqrt (2.0) * a, -3.1, 3.1) * k[1];
            return { t1, t2, 0.0, 0.0 };
        }

        void process (double* l, double* r, int n)
        {
            pend.l = armShare * std::clamp (ctl.length, 0.05, 50.0);
            pend.friction = 2.0 * std::clamp (ctl.friction, 0.0, 1.0);
            pend.nudge = ctl.nudge ? 8.0 : 0.0;
            const State aim = startFor (ctl.push, ctl.start);
            Pendulum ref; ref.l = pend.l;
            pend.targetEnergy = ref.energy (aim);
            if (! started) { pend.s = prevState = aim; started = true; }

            const double h = 1.0 / stepHz, perSample = stepHz / rate;
            for (int i = 0; i < n; ++i)
            {
                frac += perSample;
                while (frac >= 1.0) { prevState = pend.s; pend.step (h); frac -= 1.0; }
                // the arms between integration steps, for this sample
                const double t1 = prevState.t1 + frac * (pend.s.t1 - prevState.t1);
                const double t2 = prevState.t2 + frac * (pend.s.t2 - prevState.t2);
                if ((i & 15) == 0)
                {
                    f1 = centre1 (t1); f2 = centre2 (t2);
                    for (int c = 0; c < 2; ++c) { filt[0][(size_t) c].set (f1, ctl.q, rate); filt[1][(size_t) c].set (f2, ctl.q, rate); }
                }
                for (int c = 0; c < 2; ++c)
                {
                    double* x = c == 0 ? l : r;
                    if (x == nullptr) continue;
                    const double in = x[i];
                    const double b1 = filt[0][(size_t) c].process (in).band * filt[0][(size_t) c].k;     // unity at the centre
                    const double b2 = filt[1][(size_t) c].process (in).band * filt[1][(size_t) c].k;
                    const double wet = ctl.solo == 0 ? b1 : (ctl.solo == 1 ? b2 : 0.7071 * (b1 + b2));
                    x[i] = in + ctl.depth * (wet - in);
                }
                lastT1 = t1; lastT2 = t2;
            }
        }

        double energy() const { return pend.energy(); }
        double targetEnergy() const { return pend.targetEnergy; }
        const State& state() const { return pend.s; }
        double armLength() const { return pend.l; }
        double lastT1 = 0, lastT2 = 0, f1 = 400, f2 = 1600;

    private:
        double rate = 48000.0, frac = 0.0;
        Controls ctl;
        Pendulum pend;
        State prevState;
        bool started = false;
        std::array<std::array<Svf, 2>, 2> filt;
    };
}
