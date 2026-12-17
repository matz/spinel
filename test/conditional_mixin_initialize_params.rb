# A class that mixes in, under a condition, a module defining
# initialize with parameters: until the mixin runs, new reaches
# Object's initialize, which takes none.
module L
  def initialize(x) = super()
end
class E
  prepend L if ARGV.size == 99
end
p E.new.class
p((E.new(1) rescue $!.message))
class F
  include L if ARGV.size == 99
end
p F.new.class
p((F.new(1) rescue $!.message))
class G
  def ==(o) = true
  case ARGV.size when 99 then prepend L end
end
p G.new.class
class H
  prepend L if ARGV.size == 0
end
p H.new(5).class
p((H.new rescue $!.message))
module M2
  def initialize(a, b) = (@s = a + b)
  def s = @s
end
class P2
  def initialize(v) = (@s = v)
  def s = @s
end
class Q2 < P2
  include M2 if ARGV.size == 99
end
p Q2.new(4).s
