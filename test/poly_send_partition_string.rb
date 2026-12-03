# partition and rpartition sent by a runtime name, with a block that may be
# nil, to a value that is a String in one call and an Array or a Range in
# another: a String takes its separator and ignores the block, as CRuby's
# does, and an Array or a Range runs Enumerable#partition with the block.
def snd(o, m, *a, &b) = o.__send__(m, *a, &b)
def psnd(o, m, *a, &b) = o.public_send(m, *a, &b)

names = [:partition, :rpartition]
vals = ["hello", [1, 2, 3, 4], (1..4)]
p snd(vals[0], names[0], "ll")
p psnd(vals[0], names[0], "e")
p snd(vals[0], names[0], "l") { |x| x }
p psnd(vals[0], names[1], "l")
p snd(vals[1], names[0]) { |x| x.odd? }
p psnd(vals[2], names[0]) { |x| x < 3 }

class Box
  def initialize(o) = @o = o
  def cut(x, &b) = @o.partition(x, &b)
end

Box.new([1, 2])
p Box.new("a-b").cut("-")
p Box.new("a-b").cut("-") { |x| x }

# An Integer Range among the values: partition with its block walks it, and
# partition with an argument is Enumerable's ArgumentError, as CRuby's is.
def t = (yield) rescue [$!.class, $!.message]
rv = [(1..4), "a-b"]
p snd(rv[0], names[0]) { |x| x.odd? }
p t { snd(rv[0], names[0], "-") { |x| x } }
p snd(rv[1], names[0], "-")
