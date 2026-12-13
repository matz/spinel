# A require of a computed path in a method the program never names (so
# nothing calls it) never runs: the files required after the one that
# holds it keep their places, and an alias across two of them reads their
# order.
require_relative "computed_require_unnamed_method/loader"
require_relative "computed_require_unnamed_method/base"
require_relative "computed_require_unnamed_method/child"
c = Child.new
puts c.hi2
puts c.hi
puts c.bye2
p PluginSet.new(%w[a b]).names
