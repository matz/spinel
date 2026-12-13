# A require of a computed path in a method runs no earlier than the
# method's first call: called only after the program's own requires (by
# name, by a Symbol, or through another method called there), it leaves
# the files required before it their places, and an alias across two of
# them reads their order. The require then finds the file loaded.
require_relative "computed_require_called_late/loader"
require_relative "computed_require_called_late/base"
require_relative "computed_require_called_late/child"
c = Child.new
puts c.hi2
puts c.hi
puts c.bye2
dir = File.join(__dir__, "computed_require_called_late")
p Loader.load_named(File.join(dir, "base"))
p Loader.send(:load_named, File.join(dir, "child"))
p Loader.load_plugins(%w[base child])
p Loader.again(%w[child base])
p PluginSet.new(%w[base]).load_all
