// backend_select.cpp -- chooses the pattern-kernel backend at run time
// (GPU_BACKEND_PLAN.md). GR_GPU=auto (default) takes the first available of
// cuda, metal, cpu among the backends compiled into this binary; GR_GPU=cuda
// or =metal asks for exactly that and is an error if it is unavailable --
// never a silent fallback, since a run on a different backend than asked for
// is the "wrong code still runs" failure this project guards against.

#include <cstdlib>
#include <string>

#include "pattern_kernel.h"

namespace gpu {

#ifdef GR_HAVE_METAL
IPatternBackend *makeMetalPatternBackend(std::string &err);
#endif
#ifdef GR_HAVE_CUDA
IPatternBackend *makeCudaPatternBackend(std::string &err);
#endif

/// The CUDA backend; null, with why, when this binary or machine has none.
static IPatternBackend *tryCuda(std::string &why) {
#ifdef GR_HAVE_CUDA
  return makeCudaPatternBackend(why);
#else
  why = "not compiled into this binary";
  return nullptr;
#endif
}

/// The Metal backend; null, with why, when this binary or machine has none.
static IPatternBackend *tryMetal(std::string &why) {
#ifdef GR_HAVE_METAL
  return makeMetalPatternBackend(why);
#else
  why = "not compiled into this binary";
  return nullptr;
#endif
}

IPatternBackend *selectPatternBackend(std::string &chosen, std::string &err) {
  static CpuPatternBackend cpu;
  const char *env = std::getenv("GR_GPU");
  std::string want = env && *env ? env : "auto";
  if (want != "auto" && want != "cpu" && want != "metal" && want != "cuda") {
    err = "GR_GPU must be auto, cpu, metal or cuda (got '" + want + "')";
    return nullptr;
  }
  std::string why;
  IPatternBackend *b = nullptr;
  if (want == "cuda" || want == "auto") {
    b = tryCuda(why);
  }
  if (!b && (want == "metal" || want == "auto")) {
    b = tryMetal(why);
  }
  if (!b && (want == "cpu" || want == "auto")) {
    b = &cpu;
  }
  if (b) {
    chosen = b->name();
  } else {
    err = "GR_GPU=" + want + " requested but " + (want == "cuda" ? "CUDA" : "Metal") + " is unavailable: " + why;
  }
  return b;
}

} // namespace gpu
