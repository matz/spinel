# The forms of a format that inspect an operand reach its ivars' order: a
# numbered %1$p, an Array or a Hash under %s, and a splatted argument list.
class K
  def initialize(f) = (@a = 1; @b = 2 if f; @c = 3; @b = 4 unless f)
end
def addr(s) = s.gsub(/0x\h+/, "0x")
puts addr(sprintf("%1$p", K.new(true)))
puts addr(sprintf("%1$p", K.new(false)))
puts addr(format("%s", [K.new(true)]))
puts addr(format("%s", [K.new(false)]))
puts addr(format("%s", {k: K.new(false)}))
args = ["%p"]
args << K.new(true)
puts addr(sprintf(*args))
args = ["%p"]
args << K.new(false)
puts addr(sprintf(*args))
puts addr("%2$p" % [1, K.new(false)])

# a presence read beside them: the order is still kept
class L
  def initialize(f) = (@a = 1; @b = 2 if f; @c = 3; @b = 4 unless f)
  def b? = instance_variable_defined?(:@b)
end
puts addr(sprintf("%1$p", L.new(false)))
p L.new(false).b?

# String#%'s right-hand side is the argument list: the operands inside it
# that are an Array or a Hash are inspected by a %s
puts addr("%s" % [[K.new(false)]])
puts addr("%s" % [{k: {j: K.new(false)}}])
puts addr("%s and %d" % [K.new(true), 3])

# a named format reads a Hash argument's values; a positional Hash is inspected
puts addr(format("%{a}", a: K.new(true)))
puts addr(format("%<a>s", {a: [K.new(false)]}))
puts addr(format("%s", {k: {j: K.new(false)}}))
