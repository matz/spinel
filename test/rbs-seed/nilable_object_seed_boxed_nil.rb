# A signature types a value as a class (`NosB?`) and the program hands it a
# box that holds nil: a method's value (`h[k]` out of a Hash), an argument
# of a seeded parameter, a write of a seeded ivar. The nil arrives as the
# pointer's NULL, and a call nil also answers (hash, to_s, inspect) went
# to the class's own method with a NULL self: a crash where the method
# reads an ivar, the object's answer where it does not.
# spinel: rbs-seed-run
class NosB
  def initialize = @n = 7
  def hash = @n
  def to_s = "B!"
  def foo = 1
end
class NosP
  attr_reader :block
  attr_accessor :other
  def initialize(block:)
    @block = block
    @other = NosB.new
  end
  def swap(h, k) = @block = h[k]
  def hash = block.hash
  def s = block.to_s
  def o = other.to_s
end
class NosR
  attr_reader :b
  def initialize(b) = @b = b
  def s = b.to_s
end
class NosF
  def self.nos_pick(h, k)
    return h[k] if k
    h[:a]
  end
  def find(h, k) = h.fetch(k, nil)
end
def nos_pick(h, k) = h[k]
h = { a: NosB.new }
x = nos_pick(h, :z)
p x.to_s, x.hash == nil.hash, x.inspect, x.nil?
p NosP.new(block: h[:z]).s
p NosP.new(block: h[:a]).s
p NosR.new(h[:z]).s
p NosR.new(nos_pick(h, :z)).s
y = NosP.new(block: nos_pick(h, :a))
p y.o
y.other = h[:z]
p y.o
y.other = h[:a]
p y.o
p NosF.nos_pick(h, :z).to_s, NosF.nos_pick(h, :a).to_s, NosF.nos_pick(h, nil).to_s
p NosF.new.find(h, :z).to_s, NosF.new.find(h, :a).to_s
y.swap(h, :z)
p y.s
begin
  x.foo
rescue NoMethodError => e
  puts e.message
end
