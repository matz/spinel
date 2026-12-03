# `@items.select(*a, &b)` where @items is an Integer Array in one object and
# a String Array or a Struct in another: the empty splat makes the call
# with no argument, and one that is not empty raises as CRuby does.
Pair = Struct.new(:left, :right)

class Box
  def initialize(items) = @items = items
  def pick(*a, &b) = @items.select(*a, &b)
  def drop_some(*a, &b) = @items.reject(*a, &b)
  def doubled(*a, &b) = @items.map(*a, &b)
end

p Box.new([1, 2, 3]).pick { |x| x > 1 }
p Box.new(["a", "bb"]).pick { |x| x.size > 1 }
p Box.new(Pair.new(1, 5)).pick { |x| x > 2 }
p Box.new([1, 2, 3]).drop_some { |x| x > 1 }
p Box.new([1, 2, 3]).doubled { |x| x * 2 }
begin
  Box.new([1, 2, 3]).pick(1) { |x| x }
rescue ArgumentError => e
  puts e.message
end

# A program's own each that takes arguments: the splat that is not empty
# is its call, and the empty one Array#each's.
class Steps
  def each(step, &b) = [0, step, step * 2].each(&b)
end

class Walker
  def initialize(src) = @src = src
  def walk(*a, &b)
    out = []
    @src.each(*a) { |x| out << x }
    out
  end
end

p Walker.new([7, 8]).walk
p Walker.new(Steps.new).walk(5)

# A send reaches a private each that takes an argument, as CRuby's does.
class PrivateSteps
  private def each(step, &b) = [0, step].each(&b)
end

class Sender
  def initialize(src) = @src = src
  def walk(*a, &b)
    out = []
    @src.__send__(:each, *a) { |x| out << x }
    out
  end
end

p Sender.new([7, 8]).walk
p Sender.new(PrivateSteps.new).walk(5)

# String#partition takes its separator: the splat that is not empty is its
# call, and the empty one Array#partition's with the block.
class Parts
  def initialize(src) = @src = src
  def split(*a, &b) = @src.partition(*a, &b)
end

p Parts.new([1, 2, 3]).split { |x| x > 1 }
p Parts.new("hello").split("ll") { |x| x }
p Parts.new("a-b").split("-")
