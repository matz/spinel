# A send of a name read at run time on a builtin's value: a Data or Struct
# value's own methods, a true's or a Rational's, Kernel's public methods that
# take the block (then, tap), a literal block a reader leaves unused, and a
# top-level def reached with a block.
Point = Data.define(:x, :y)
Pair = Struct.new(:a, :b)
i = ARGV.size

a = Point.new(1, 2)
p a.send([:with, :itself][i], **{ x: 10, y: 20 })
p a.public_send([:to_h, :itself][i])
p a.send([:members, :itself][i]), a.__send__([:deconstruct, :itself][i])
s = Pair.new(1, 2)
p s.send([:to_a, :itself][i]), s.public_send([:dig, :itself][i], :a)

t = true
p t.send([:&, :itself][i], false), t.public_send([:to_s, :itself][i])
r = Rational(1, 2)
p r.send([:numerator, :itself][i]), r.send([:+, :itself][i], 1)

p({ 1 => 2 }.send([:then, :itself][i]) { |v| v.size })
p 5.send([:tap, :itself][i]) { |v| v + 1 }
p [1, 2].public_send([:yield_self, :itself][i]) { |v| v.sum }

class P
  def initialize = @a = 3
end
def snd(o, m, a) = o.__send__(m, a) { |b| b }
p snd(P.new, "instance_variable_" + "get", :@a)
p [3, 4].send([:first, :itself][i]) { |b| b }

def custom_top = "custom_top"
p true.send(:custom_top) { |b| b }
p 5.send(:custom_top) { |b| b }
