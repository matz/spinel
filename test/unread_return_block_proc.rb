# A call that is the last statement of a block whose answers Ruby throws
# away does not read the method's value, also where the block runs as a
# proc: `bag.each` dispatches to One#each or Two#each, whose yields drop
# the block's answers, through a proc whose answer slot the C still
# fills. tallied compiles as a void C function, and the slot takes nil.
class Acc
  def initialize
    @parts = []
  end
  attr_reader :parts

  def add(x)
    @parts << x
  end
end

class One
  def each
    yield 1
    self
  end
end

class Two
  def each
    [2, 3].each { |x| yield x }
    self
  end
end

class Fit
  def initialize(acc)
    @acc = acc
  end

  def tallied(x)
    @acc.add(x + 300) if x > 0
  end

  def run(n)
    bag = n > 9 ? One.new : Two.new
    bag.each { |x| tallied(x) }
    other = n > 9 ? Two.new : One.new
    other.each { |x| tallied(x) }
    @acc.parts.size
  end
end

acc = Acc.new
p Fit.new(acc).run(ARGV.size)
p acc.parts
