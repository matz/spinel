# As include_hook_in_unplaced_file.rb, for `singleton_class.prepend M`,
# which the lowering makes an extend with a mark: CRuby fires M.prepended
# (not extended) on the singleton class, and the load record cannot tell
# what M names in a file the load order does not place. Refused, not
# compiled without the hook.
def load_x(t) = require File.join(__dir__, "sclass_prepend_hook_in_unplaced_file", "#{t}_x")
require_relative "sclass_prepend_hook_in_unplaced_file/m"
require_relative "sclass_prepend_hook_in_unplaced_file/c"
load_x(ARGV[0]) if ARGV.size > 5
p :done
