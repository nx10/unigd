

#include <cpp11/R.hpp>
#include <cpp11/function.hpp>
#include <cpp11/protect.hpp>

// clang-format off
#define R_NO_REMAP
#include <R_ext/GraphicsEngine.h>
#include <R_ext/GraphicsDevice.h>
// clang-format on

#include <string>

#include "debug_print.h"
#include "plot_history.h"

namespace unigd
{
bool PlotHistory::replay_current(pDevDesc dd)
{
  pGEDevDesc gdd = desc2GEDesc(dd);
  if (gdd->dirty)
  {  // avoid trying to replay list if there has been no drawing
    try
    {
      cpp11::safe[GEplayDisplayList](gdd);
    }
    catch (const cpp11::unwind_exception&)
    {
      // An R error or interrupt: the caller cleans up and lets it through.
      throw;
    }
    catch (...)
    {
      debug_print("GEplayDisplayList error\n");
      return false;
    }
  }
  return true;
}

namespace
{
void play_display_list(void* t_gdd)
{
  GEplayDisplayList(static_cast<pGEDevDesc>(t_gdd));
}
}  // namespace

bool PlotHistory::replay_current_isolated(pDevDesc dd)
{
  pGEDevDesc gdd = desc2GEDesc(dd);
  if (!gdd->dirty)
  {
    return true;
  }
  using namespace cpp11::literals;
  auto options = cpp11::package("base")["options"];
  cpp11::sexp old = options("show.error.messages"_nm = false);
  // A top-level context: no calling handlers, errors end here.
  const bool ok = R_ToplevelExec(&play_display_list, gdd);
  options(old);
  return ok;
}

PlotHistory::PlotHistory() : m_items() {}

void PlotHistory::put(R_xlen_t t_index, SEXP t_snapshot)
{
  if (m_items.size() <= t_index)
  {
    m_items.resize(t_index + 1);
  }
  m_items[t_index] = t_snapshot;
}

bool PlotHistory::put_current(R_xlen_t t_index, pDevDesc dd)
{
  pGEDevDesc gdd = desc2GEDesc(dd);
  if (gdd->displayList != R_NilValue)
  {
    try
    {
      put(t_index, cpp11::safe[GEcreateSnapshot](gdd));
    }
    catch (...)
    {
      debug_print("GEcreateSnapshot error\n");
      return false;
    }
    return true;
  }
  return false;
}

void PlotHistory::put_last(R_xlen_t t_index, pDevDesc dd)
{
  put(t_index, desc2GEDesc(dd)->savedSnapshot);
}

void PlotHistory::clear()
{
  m_items.clear();
}

bool PlotHistory::play(R_xlen_t t_index, pDevDesc dd)
{
  SEXP snap = R_NilValue;
  if (get(t_index, &snap))
  {
    try
    {
      cpp11::safe[GEplaySnapshot](snap, desc2GEDesc(dd));
    }
    catch (const cpp11::unwind_exception&)
    {
      throw;  // see replay_current()
    }
    catch (...)
    {
      debug_print("GEplaySnapshot error\n");
      return false;
    }
    return true;
  }
  return false;
}

bool PlotHistory::get(R_xlen_t t_index, SEXP* t_snapshot)
{
  if (m_items.size() <= t_index)
  {
    *t_snapshot = R_NilValue;
    return false;
  }
  *t_snapshot = m_items[t_index];
  return *t_snapshot != R_NilValue;
}

bool PlotHistory::remove(R_xlen_t t_index)
{
  if (m_items.size() <= t_index)
  {
    return false;
  }
  m_items.erase(t_index);
  return true;
}

}  // namespace unigd
