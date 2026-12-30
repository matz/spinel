# spinel: not-cruby -- ffi_source is Spinel's own
# An ffi_source fragment uses the types and static functions another one
# declares: of a file its own file requires, also where a method runs the
# require or each branch of an `if` has its own, and of a module written ahead
# of it in the same body. It stands after that one in the C.
require_relative "ffi_source_order/hits"

def load_late = require_relative("ffi_source_order/late")

module Outer
  module Inner
    ffi_source "typedef int outer_inner_t;\n"
  end
  ffi_source "outer_inner_t outer_two(void) { return 2; }\n"
  ffi_func :outer_two, [], :int
end

load_late
puts Hits.hits_bump, Hits.hits_bump
puts Late.late_bump
puts Outer.outer_two

if ARGV.empty?
  require_relative "ffi_source_order/one"
  puts One.one_get
else
  require_relative "ffi_source_order/two"
  puts Two.two_get
end

# a file only a method loads, of a type written after the method
def load_plugin = require_relative("ffi_source_order/plugin")
require_relative "ffi_source_order/extra"

module Host
  ffi_source "typedef struct { int v; } host_box;\n"
end

load_plugin
puts Plugin.plugin_run
