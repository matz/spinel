# What a class body calls before the def an alias takes may load a file only
# where a method of the program's can answer it: another class's instance
# method does not answer on the class Object, nor on the class whose body it
# is. (A require of a computed path leaves the order of the files unknown.)
def locs_load(path) = require(path)
locs_load(ARGV[0]) if ARGV[0]
require_relative "load_order_class_self/base"
require_relative "load_order_class_self/sub"

p LocsSub.new.secure?, LocsSub.new.react, LocsSub.kind
p LocsOther.new.respond_to?(:hit), LocsOther.new.include(1, 2)
