

#include <cpp11/R.hpp>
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
namespace
{
struct play_call
{
  pGEDevDesc gdd;
  SEXP snapshot;  // R_NilValue: the display list
  std::string* error;
  bool failed;
};

SEXP play_body(void* t_data)
{
  auto* call = static_cast<play_call*>(t_data);
  if (call->snapshot == R_NilValue)
  {
    GEplayDisplayList(call->gdd);
  }
  else
  {
    GEplaySnapshot(call->snapshot, call->gdd);
  }
  return R_NilValue;
}

// R error handler: no C++ exception may leave it.
SEXP play_error(SEXP t_condition, void* t_data)
{
  auto* call = static_cast<play_call*>(t_data);
  call->failed = true;
  SEXP msg_call = PROTECT(Rf_lang2(Rf_install("conditionMessage"), t_condition));
  SEXP msg = PROTECT(Rf_eval(msg_call, R_BaseEnv));
  if (TYPEOF(msg) == STRSXP && Rf_xlength(msg) > 0)
  {
    call->error->assign(Rf_translateCharUTF8(STRING_ELT(msg, 0)));
  }
  UNPROTECT(2);
  return R_NilValue;
}

bool try_play(pGEDevDesc t_gdd, SEXP t_snapshot, std::string* t_error)
{
  play_call call{t_gdd, t_snapshot, t_error, false};
  cpp11::safe[R_tryCatchError](&play_body, &call, &play_error, &call);
  return !call.failed;
}
}  // namespace

bool PlotHistory::can_replay_current(pDevDesc dd)
{
  pGEDevDesc gdd = desc2GEDesc(dd);
  return gdd->dirty && gdd->displayList != R_NilValue;
}

bool PlotHistory::replay_current(pDevDesc dd, std::string* t_error)
{
  return try_play(desc2GEDesc(dd), R_NilValue, t_error);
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

bool PlotHistory::has(R_xlen_t t_index)
{
  SEXP snap;
  return get(t_index, &snap);
}

bool PlotHistory::play(R_xlen_t t_index, pDevDesc dd, std::string* t_error)
{
  SEXP snap = R_NilValue;
  if (!get(t_index, &snap))
  {
    return false;
  }
  return try_play(desc2GEDesc(dd), snap, t_error);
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
