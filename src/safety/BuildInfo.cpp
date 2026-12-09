// The build number and commit this binary was built from (CI sets them; a local build says "local").
#include "TonkoriBuildInfo.h"

namespace tonkori::build
{
    const char* number() { return TONKORI_BUILD_NUMBER_TEXT; }
    const char* commit() { return TONKORI_COMMIT_TEXT; }
}
