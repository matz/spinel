# spinel: gc-stress
# A class-value constructor holds its block across argument binding.
# Nested constructions in arguments and defaults each have their own block.
class Inner
  def initialize(&blk)
    @blk = blk
  end

  def read = @blk ? @blk.call : :none
end

class Wrapper
  def initialize(a = Inner.new, b = Inner.new { :inner }, &blk)
    @a = a
    @b = b
    @blk = blk
  end

  def values = [@a.read, @b.read, @blk.call]
end

class Other < Wrapper
end

def defaults(k) = k.new { :outer }
def explicit(k) = k.new(Inner.new { :argument }) { :outer }

w = defaults(Wrapper)
v = explicit(Other)
GC.start
p w.values
p v.values
