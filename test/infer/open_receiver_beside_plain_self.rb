# A call on a value of any class joins its elements with those of no self that holds none: neither a number's `dup` (date loads
# builtins/numeric.rb) nor the `<<` of a module only plain objects mix in. Each joined every receiver of a call of the name, and
# the elements of one Array were those of all. (the facts of `eat` are read by infer-test)
require "date"

module Inst
  def <<(x) = self
end

class Plain
  include Inst
end

class Apple
  def eat = :apple
end

class Pear
  def eat = :pear
end

def any(x) = Marshal.load(Marshal.dump(x))

apples = [Apple.new]
pears = [Pear.new]
a = any(3)
a = apples if ARGV.empty?
b = any(3)
b = pears if ARGV.empty?
a.dup
b.dup
a << Apple.new
b << Pear.new
raise "apples" unless apples.last.eat == :apple && apples.size == 2
raise "pears" unless pears.last.eat == :pear && pears.size == 2
