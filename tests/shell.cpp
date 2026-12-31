#include "../src/shell.hpp"
#include <cassert>
int main(){
    using startup::selectShell;
    assert(selectShell("","","/bin/bash","/bin/sh")=="/bin/bash");
    assert(selectShell("","","/missing","/bin/sh")=="/bin/sh");
    assert(selectShell("","/bin/sh","/bin/bash","")=="/bin/sh");
    assert(selectShell("/bin/bash","/bin/sh","","")=="/bin/bash");
    assert(selectShell("/missing","","/bin/bash","").empty());
    assert(selectShell("","","/bin/false","/bin")=="/bin/bash");
    assert(!startup::usable("relative"));
    if (startup::usable("/usr/bin/zsh"))
        assert(selectShell("","","/usr/bin/zsh","/bin/sh")=="/usr/bin/zsh");
}
