# A local variable that shares a method's name does not call the method:
# a computed require in Loader.load_plugin, called only after the
# program's own requires, leaves those files their places even where a
# local or a parameter named `load_plugin` stands in a method builtin code
# may call (to_s, inspect), and an alias across two of them reads their
# order.
require_relative "computed_require_local_named_alike/loader"
require_relative "computed_require_local_named_alike/base"
require_relative "computed_require_local_named_alike/child"
c = Child.new
puts c.hi2
puts c.to_s
puts c.inspect
p Loader.load_plugin(File.join(__dir__, "computed_require_local_named_alike", "base"))
