# load_x's require has a path computed at run time, which may run any file
# first, so the load order places neither file below. C's `include M` then
# names no module the load record can tell, and the walk fires M's
# `self.included` only for a module it names: the hook would not run (CRuby
# prints "included C"). Refused, not compiled without it.
def load_x(t) = require File.join(__dir__, "include_hook_in_unplaced_file", "#{t}_x")
require_relative "include_hook_in_unplaced_file/m"
require_relative "include_hook_in_unplaced_file/c"
load_x(ARGV[0]) if ARGV.size > 5
p :done
