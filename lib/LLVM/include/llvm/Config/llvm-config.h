#pragma once

// WonderLeak builds only the static demangler subset. DemangleConfig.h uses
// this in place of LLVM's generated configuration for export annotations.
#define LLVM_BUILD_STATIC
