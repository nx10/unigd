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
  // Whether the device's display list has drawing to replay.
  static bool can_replay_current(pDevDesc dd);
  // Replay the device's display list. An R error ends the replay: false, with
  // its message in *t_error. Interrupts and other jumps propagate as
  // cpp11::unwind_exception.
  static bool replay_current(pDevDesc dd, std::string* t_error);

  PlotHistory();

  void put(R_xlen_t index, SEXP snapshot);
  // False if there is no display list to snapshot (e.g. inhibited).
  // Interrupts propagate as cpp11::unwind_exception.
  bool put_current(R_xlen_t index, pDevDesc dd);
  void put_last(R_xlen_t index, pDevDesc dd);
  bool get(R_xlen_t index, SEXP* snapshot);

  bool remove(R_xlen_t index);

  void clear();
  bool has(R_xlen_t index);
  // Replay snapshot index, like replay_current().
  bool play(R_xlen_t index, pDevDesc dd, std::string* t_error);

 private:
  cpp11::writable::list m_items;
};

}  // namespace unigd
#endif /* __UNIGD_PLOT_HISTORY_H__ */
