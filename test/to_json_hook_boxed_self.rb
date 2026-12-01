# A class's #to_json taken from a module included into the core classes, as
# a JSON encoder library installs one: the hook that serializes a nested
# object dispatches on a subclass of Array or Hash and on a plain class to
# the method of Array's, Hash's or Object's, whose self is the boxed value.
# Beside it, as_json reopenings whose Symbol version answers no value.
# (The hook is asked for a plain object; a subclass of Array or Hash is
# written as its container by the json package, so only the build of its
# arm is exercised here.)
require "json"
module Enc
  def to_json(options = nil); raise(NotImplementedError, "pruned: to_json"); end
end
class Object; def as_json(options = nil); raise(NotImplementedError, "pruned: Object#as_json"); end; end
module Enumerable; def as_json(options = nil); raise(NotImplementedError, "pruned: Enumerable#as_json"); end; end
class Symbol; def as_json(options = nil); raise(NotImplementedError, "pruned: Symbol#as_json"); end; end
class TrueClass; include(Enc); end; class String; include(Enc); end; class NilClass; include(Enc); end; class Integer; include(Enc); end; class Hash; include(Enc); end; class Float; include(Enc); end; class FalseClass; include(Enc); end; class Array; include(Enc); end; class Object; include(Enc); end
class Bag < Array
  def as_json(options = nil) = to_a
  def total = sum
end
class Opts < Hash
  def [](k) = super(k.to_s)
end
class Pt
  def as_json(options = nil) = { "x" => @x }
  def initialize(x) = @x = x
  attr_reader :x
end
b = Bag.new([1, 2, 3])
o = Opts.new
o["a"] = 1
pt = Pt.new(5)
p b.total, o["a"], pt.x
puts JSON.generate({ "n" => 1, "s" => "x", "l" => [1, 2], "t" => true })
puts JSON.generate([b.total, o.size, pt.x])
puts JSON.generate({ "sum" => b.sum, "keys" => o.keys })
