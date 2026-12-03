# load_x's require has a path computed at run time, which may run any file
# first, so the load order places neither file below. In C's
# `include Comparable, M` the load record cannot tell what M names, so the
# statement calls M's `self.included` itself where it runs.
def load_x(t) = require File.join(__dir__, "include_hook_in_unplaced_file", "#{t}_x")
require_relative "include_hook_in_unplaced_file/m"
require_relative "include_hook_in_unplaced_file/c"
load_x(ARGV[0]) if ARGV.size > 5
p C.ancestors.include?(Comparable)
p :done
