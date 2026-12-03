# As include_hook_in_unplaced_file.rb, in a `class << self`: its `include M`
# fires M.included on the singleton class (not extended), and the load
# record cannot tell what M names in a file the load order does not place.
# Refused, not compiled without the hook.
def load_x(t) = require File.join(__dir__, "sclass_include_hook_in_unplaced_file", "#{t}_x")
require_relative "sclass_include_hook_in_unplaced_file/m"
require_relative "sclass_include_hook_in_unplaced_file/d"
load_x(ARGV[0]) if ARGV.size > 5
p :done
