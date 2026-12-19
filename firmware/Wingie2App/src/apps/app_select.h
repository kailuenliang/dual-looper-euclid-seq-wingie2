// Pick which app the emulator, firmware and tests build.  Add your own apps
// under apps/ and point W2App at them.
#pragma once
#include "dld/dld.h"
typedef dld::DualLoopingDelay W2App;

// The first app, a record/overdub looper:
//   #include "looper/looper.h"
//   typedef looper::Looper W2App;
