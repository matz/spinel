# An object that responds to to_ary by method_missing is converted to an Array
# where CRuby converts one: respond_to_missing?(:to_ary, true) is asked first.
class D
  def initialize(a) = @a = a
  def method_missing(n, *x) = @a.respond_to?(n) ? @a.send(n, *x) : super
  def respond_to_missing?(n, p = false) = @a.respond_to?(n, p)
end

o = D.new([1, 2])
a, b = o
p a, b
a, (b, c), *d = 0, o, 3
p a, b, c, d
[o].each { |x, y| p [x, y] }
[[o]].each { |((x, y))| p [x, y] }
[o].each_with_index { |(x, y), i| p [x, y, i] }
{ k: o }.each { |k, (x, y)| p [k, x, y] }
p [[0], [o]].flatten.size
p [o, D.new([3, 4])].to_h { |x, y| [x, y] }
p [o].flat_map { |x| x }
pr = proc { |x, y = 9, *z| [y, z] }
p pr.call(D.new([1, 2, 3])), pr.call(D.new([1]))
puts [o, 5]

def pair(v)
  x, y = v
  [x.class, y]
end
p pair(o), pair([3, 4]), pair(5), pair(D.new(5)), pair(D.new({ a: 1 }))

# the calls the conversion makes
class Log
  def method_missing(n, *a)
    puts "method_missing #{n} #{a}"
    n == :to_ary ? [7, 8] : super
  end

  def respond_to_missing?(n, all)
    puts "respond_to_missing? #{n} #{all}"
    n == :to_ary
  end
end
a, b = Log.new
p a, b
[Log.new].each { |x| p x.class }
[Log.new].each { |x, y| p y }

# a nil keeps the object one value, and another result is a TypeError
class Gives
  def initialize(v) = @v = v
  def method_missing(n, *a) = n == :to_ary ? @v : super
  def respond_to_missing?(n, all = false) = n == :to_ary || super
end
g = Gives.new(nil)
a, b = g
p a.equal?(g), b
[g].each { |x, y| p x.equal?(g), y }
begin
  a, b = Gives.new(5)
rescue TypeError => e
  puts e.message
end

# hooks from a module, from a superclass, and one a subclass overrides
module Forward
  def method_missing(n, *x) = @to.respond_to?(n) ? @to.public_send(n, *x) : super
  def respond_to_missing?(n, all = false) = @to.respond_to?(n, all)
end

class Box
  include Forward
  def initialize(to) = @to = to
end

class Shut < D
  def respond_to_missing?(n, p = false) = n != :to_ary && super
end
a, b = Box.new([5, 6])
p a, b
s = Shut.new([1, 2])
a, b = s
p a.equal?(s), b

# reflection and a call of to_ary go to the hooks
p D.instance_methods(false), D.private_method_defined?(:to_ary), D.method_defined?(:to_ary)
p o.respond_to?(:to_ary), D.new(5).respond_to?(:to_ary, true), o.to_ary
p [1, 2] == Gives.new(nil)
begin
  D.new(5).to_ary
rescue NoMethodError => e
  puts e.message
end

# Array#join asks to_str, then to_ary, then to_s
class Name
  def initialize(s) = @s = s
  def to_s = "to_s"
  def method_missing(n, *a) = n.start_with?("to_") ? @s : super
  def respond_to_missing?(n, all = false) = n.start_with?("to_") || super
end

class Both < Name
  def to_str = "own"
end
names = ["a", Name.new("b" * 2), [Both.new("c")]]
p names.join(","), names * "-", [Name.new("d")].join, [o, D.new("e")].join(" ")
begin
  p [Name.new(5)].join
rescue TypeError => e
  puts e.message
end

# where Array takes no part of the object
p [1, 2] <=> D.new(5), String(Both.new("b"))
begin
  [Name.new("b")].transpose
rescue TypeError => e
  puts e.message
end
x = [1, 2, 3]
x[0, 1] = D.new(5)
p x.size, x[1]
p [[0], Name.new("b")].size, "#{Name.new("b")}"

# a to_str of the class's own that gives nil is the answer: method_missing is not asked for it
class NilStr < Name
  def to_str = nil
  def method_missing(n, *a) = n == :to_ary ? nil : super
end
p [NilStr.new("x")].join

# a class named Array inside a module is no Array
module Inner
  class Array
    def initialize(to) = @to = to
    def method_missing(n, *x) = @to.respond_to?(n) ? @to.public_send(n, *x) : super
    def respond_to_missing?(n, all = false) = @to.respond_to?(n, all)
  end
  class Kid < Array; end
end
a, b = Inner::Array.new([7, 8])
p a, b
a, b = Inner::Kid.new([9, 10])
p a, b

# a method the program names as the compiler might is its own
class Plain
  def __missing_to_str = "wrong"
  def to_s = "right"
end
p Plain.instance_methods(false).sort, [Plain.new].join, Plain.new.__missing_to_str

# a superclass the constant lookup finds in an ancestor of the class around it, or in a module that one includes
class Parent
  class Array; end
end
module Shelf
  class Array; end
end
class Outer < Parent
  class Kid < Array
    include Forward
    def initialize(to) = @to = to
    def method_missing(n, *) = n == :to_ary ? @to : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
class Second < Outer; end
class Third < Second
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [3, 4] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
class Holder
  include Shelf
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [5, 6] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
a, b = Outer::Kid.new([1, 2])
p [a, b]
a, b = Third::Kid.new
p [a, b]
a, b = Holder::Kid.new
p [a, b]

# String#% with one such object asks too: one argument where the hooks give
# no Array, the Array's elements where they do
class Forwards
  def method_missing(n, *a) = super
  def respond_to_missing?(n, p = false) = super
end
class Silent
  def method_missing(n, *a) = super
  def respond_to_missing?(n, p = false) = false
end
class Spread
  def method_missing(n, *a) = n == :to_ary ? [1, 2] : super
  def respond_to_missing?(n, p = false) = n == :to_ary || super
end
def shown(s) = s.sub(/0x\h+/, "")
x = Forwards.new
puts shown("%s" % x), shown(format("%s", x))
y = Silent.new
puts shown("<%s>" % y), shown(format("<%s>", y))
puts "%s-%s" % Spread.new
puts shown("%s" % [Forwards.new, 3][ARGV.size])
