#pragma once

#include <atomic>

// Kids mode is a process-wide switch that the controllers consult before they change anything (delete, tags, share,
// albums, editing …): the interface hides the actions, this is the second lock behind it. Never persisted.
namespace KidsMode {
inline std::atomic_bool &flag()
{
    static std::atomic_bool f{false};
    return f;
}
inline bool active() { return flag().load(); }
inline void setActive(bool on) { flag().store(on); }
}
