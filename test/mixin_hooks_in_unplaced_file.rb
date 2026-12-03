# As include_hook_in_unplaced_file.rb, for each mixin form: the load order
# places neither file below, so the record cannot tell what the constants
# in c.rb name, and each include, extend and prepend calls the hook of the
# module its constant holds where the statement runs (B has none: Module's
# no-op). A module that is an ancestor already fires its hook again.
def load_x(t) = require File.join(__dir__, "mixin_hooks_in_unplaced_file", "#{t}_x")
require_relative "mixin_hooks_in_unplaced_file/mods"
require_relative "mixin_hooks_in_unplaced_file/c"
load_x(ARGV[0]) if ARGV.size > 5
p C.new.a, C.new.b
p D.ancestors.take(3)
p :done
