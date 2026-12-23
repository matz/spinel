# pretty_print and pretty_print_cycle on the core classes and Object, which
# the pretty_print of a wrapper calls.
require "pp"

class Wrap
  def initialize(v) = @v = v
  def pretty_print(q) = q.group(1, "<", ">") { @v.pretty_print(q) }
  def pretty_print_cycle(q) = @v.pretty_print_cycle(q)
end

Point = Struct.new(:x, :y)
Dot = Data.define(:x)
class Shown
  def inspect = "shown"
end
class Bare; end

[1, 1.5, 2r, :a, "s", nil, true, false, String, Comparable, 1..2, [1, [2]], [], { "a" => 1, b: nil }, {},
 Point.new(1, 2), Dot.new(3), Shown.new].each { |v| pp Wrap.new(v) }
puts Wrap.new(Bare.new).pretty_inspect.sub(/0x\h+/, "0x")
class Bare
  def initialize = @a = [1]
end
puts Wrap.new(Bare.new).pretty_inspect.sub(/0x\h+/, "0x")

# a cycle
a = [1]
a << Wrap.new(a)
pp a
h = {}
h[:self] = h
pp h

# a subclass of a core class with its own pretty_print
class Pairs < Hash
  def pretty_print(q) = q.text("Pairs(#{size})")
end
pp Pairs.new, [Pairs[1, 2]]
class Row < Struct.new(:id)
  def pretty_print(q) = q.text("Row #{id}")
end
pp Row.new(3)

p [].respond_to?(:pretty_print), Object.new.respond_to?(:pretty_print_cycle)
pp({ "key" * 10 => ["value" * 6] * 3, short: 1 })

# A pretty_print that pp cannot call, or that calls a missing method: pp
# prints the short form
def short(*values) = puts(values.map { |v| PP.pp(v, +"") }.join.gsub(/0x\h+/, "0x"))

class Hidden
  def initialize = @a = 1
  private def pretty_print(q) = q.text("p")
end
class Guarded
  protected def pretty_print(q) = q.text("p")
end
class Missing
  def pretty_print(q)
    q.text("half ")
    q.nope
  end
end
class Items < Array
  def pretty_print(q) = q.nope
end
class Pair < Struct.new(:a)
  def pretty_print(q) = q.nope
end
# answers each name, and nil for the names of its ivars
class Anything
  def initialize = @a = 1
  def method_missing(name, *args) = nil
  def respond_to_missing?(name, include_private = false) = true
end
short Hidden.new, [Hidden.new], Guarded.new, Missing.new, Items[1], Pair.new(1), Anything.new

# pretty_print_cycle on a core value
def cycle(value)
  q = PP.new(+"", 79)
  q.guard_inspect_key { value.pretty_print_cycle(q) }
  q.flush
  puts q.output.gsub(/0x\h+/, "0x")
end

[1, 1.5, :a, nil, true, "s", 1..2, Set[], Set[1], Data.define(:x).new(1)].each { |v| cycle v }
Named = Data.define(:x)
cycle Named.new(1)

# A BasicObject, or a value that overrides what the short form reads, does
# not cut its container short
class Basic < BasicObject
  def initialize = @a = 1
end
class Blank < BasicObject; end
Box = Struct.new(:v)
class Holder
  def initialize(v) = @v = v
end
class Odd
  def initialize = @a = 1
  def class = nope()
  def instance_variables = nope()
  def object_id = nope()
  def inspect = nope()
  def to_s = nope()
  def pretty_print(q) = q.nope
end
class Odder < Array
  def class = 5
  def instance_variables = nil
  def pretty_print(q) = q.nope
end
short Basic.new, Blank.new, [1, Basic.new, 2], { a: Basic.new }, Box.new(Basic.new), Holder.new(Basic.new),
      [[Blank.new], 3], [1, Odd.new, Odder[1], 2]

# an object of BasicObject itself, and one with a singleton method
bare = BasicObject.new
single = BasicObject.new
def single.hello = 1
short bare, single, [1, bare, 2], { a: bare }, Box.new(bare), Holder.new(bare), Data.define(:d).new(bare)
puts PP.pp([bare, Basic.new, Blank.new], +"", 10).gsub(/0x\h+/, "0x")
