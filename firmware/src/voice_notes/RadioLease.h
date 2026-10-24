#pragma once
#include <atomic>
namespace mindos {
// The activity task reserves the radio before entering any foreground network flow.
class RadioLease {
  enum class Owner { Idle, Background, Foreground };
  std::atomic<Owner> owner{Owner::Idle};
  std::atomic<bool> foregroundWanted{false};

 public:
  bool acquireBackground() {
    if (foregroundWanted.load()) return false;
    Owner expected = Owner::Idle;
    if (!owner.compare_exchange_strong(expected, Owner::Background)) return false;
    if (foregroundWanted.load()) {
      releaseBackground();
      return false;
    }
    return true;
  }
  void releaseBackground() {
    Owner expected = Owner::Background;
    owner.compare_exchange_strong(expected, Owner::Idle);
  }
  bool requestForeground() {
    foregroundWanted = true;
    Owner expected = Owner::Idle;
    return owner.compare_exchange_strong(expected, Owner::Foreground) || expected == Owner::Foreground;
  }
  void allowBackground() {
    Owner expected = Owner::Foreground;
    owner.compare_exchange_strong(expected, Owner::Idle);
    foregroundWanted = false;
  }
};
}  // namespace mindos
