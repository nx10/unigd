#ifndef __UNIGD_PLOT_HISTORY_H__
#define __UNIGD_PLOT_HISTORY_H__

#include <cpp11/list.hpp>
#define R_NO_REMAP
#include <R_ext/GraphicsEngine.h>
#include <string>

namespace unigd
{
class PlotHistory
{
 public:
  // Replay the current graphics device state
  static bool replay_current(pDevDesc dd);
  // Like replay_current(), isolated from calling handlers and without error
  // messages: errors only make it return false.
  static bool replay_current_isolated(pDevDesc dd);

  PlotHistory();

  void put(R_xlen_t index, SEXP snapshot);
  bool put_current(R_xlen_t index, pDevDesc dd);
  void put_last(R_xlen_t index, pDevDesc dd);
  bool get(R_xlen_t index, SEXP* snapshot);

  bool remove(R_xlen_t index);

  void clear();
  bool play(R_xlen_t index, pDevDesc dd);

 private:
  cpp11::writable::list m_items;
};

}  // namespace unigd
#endif /* __UNIGD_PLOT_HISTORY_H__ */
