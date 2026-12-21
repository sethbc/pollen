#pragma once

#include <cmath>

namespace pollen
{
/** Stops a parameter jumping when the pots are shared between tracks.
 *
 *  When you switch tracks, the pots are still where you left them for the
 *  last track. A pot only takes over the new track's parameter once you turn
 *  it past kThreshold from where it was at the switch, so selecting a track
 *  never changes its sound by itself.
 */
class PotTakeover
{
  public:
    static constexpr float kThreshold = 0.03f;

    /** Call when the pot's target changes, with the pot's current value. */
    void Reset(float pot_value)
    {
        ref_  = pot_value;
        live_ = false;
    }

    /** Call with each new pot reading.
     *  @return true if the pot controls its parameter now.
     */
    bool Process(float pot_value)
    {
        if(!live_ && std::fabs(pot_value - ref_) > kThreshold)
            live_ = true;
        return live_;
    }

    bool Live() const { return live_; }

  private:
    float ref_  = 0.f;
    bool  live_ = false;
};

} // namespace pollen
