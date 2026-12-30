// Keeps a stereo pair under full scale without bending the wave: it sees 1.5 ms ahead and turns down
// smoothly before a peak arrives, then lets go.  Below the ceiling it changes nothing (but the 1.5 ms).
#pragma once
#include <cmath>

namespace rfp {

class Limiter {
 public:
  static constexpr int kAhead = 64;
  static constexpr float kCeiling = 0.94f;
  void run(float &l, float &r) {
    const float peak = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r), need = peak > kCeiling ? kCeiling / peak : 1.f;
    // the lowest gain anything still in the window needs, held until that peak has left
    if (need <= low_) { low_ = need; left_ = kAhead; }
    need_[at_] = need;
    if (left_ > 0 && --left_ == 0) { low_ = 1.f; for (int i = 0; i < kAhead; i++) if (need_[(at_ + 1 + i) & (kAhead - 1)] <= low_) { low_ = need_[(at_ + 1 + i) & (kAhead - 1)]; left_ = i + 1; } if (low_ >= 1.f) left_ = 0; }
    slow_ += (1.f - slow_) * 0.00025f;  // lets go in about 90 ms
    if (slow_ > low_) slow_ = low_;
    // averaged over the window, so the gain is down in time and has no corners
    const double was = gain_[at_]; gain_[at_] = slow_; sum_ += (double)slow_ - was;
    const float g = (float)(sum_ / kAhead), a = l_[at_], b = r_[at_];
    l_[at_] = l; r_[at_] = r; at_ = (at_ + 1) & (kAhead - 1);
    l = a * g; r = b * g;
  }
  Limiter() { for (int i = 0; i < kAhead; i++) { need_[i] = gain_[i] = 1.f; l_[i] = r_[i] = 0.f; } }

 private:
  float need_[kAhead], gain_[kAhead], l_[kAhead], r_[kAhead];
  float low_ = 1.f, slow_ = 1.f; double sum_ = kAhead; int at_ = 0, left_ = 0;
};

}  // namespace rfp
