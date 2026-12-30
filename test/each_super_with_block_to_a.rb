# An #each that calls super with a block of its own, in a class whose parent the program makes no object of: to_a, count,
# include? and sort read what that block yields. They read the parent's elements, and the block never ran.
class Numbers
  include Enumerable
  def each
    [1, 2, 3].each { |x| yield x }
  end
end
class Doubled < Numbers
  def each
    super { |x| yield x * 2 }
  end
end
d = Doubled.new
p d.to_a, d.entries, d.count, d.count(4), d.include?(6), d.include?(3), d.first(2), d.sort
p d.map { |x| x + 1 }, d.each_slice(2).to_a, d.each_with_index.to_a

# several values, more yields than the parent's, and an ensure in both
class Closing
  include Enumerable
  attr_reader :log
  def initialize = @log = []
  def each
    yield 1
    yield 2
  ensure
    @log << :parent
  end
end
class Pairs < Closing
  def each
    super do |x|
      yield x, x.to_s
      yield nil if x == 2
    end
    self
  ensure
    @log << :own
  end
end
pairs = Pairs.new
p pairs.to_a, pairs.log, pairs.include?(nil), pairs.count

# three deep, a block parameter called in the middle one
class Source
  include Enumerable
  def each(&b) = [1, 2, 3].each(&b)
end
class Shifted < Source
  def each(&b) = super { |x| b.call(x + 1) }
end
class Big < Shifted
  def each = super { |x| yield x if x > 2 }
end
p Big.new.to_a, Big.new.count(4), Big.new.min, Big.new.sum

# a parent the program does make an object of
class Plain
  include Enumerable
  def each = yield(7)
end
class Twice < Plain
  def each = super { |x| yield x; yield x }
end
p Plain.new.to_a, Twice.new.to_a, [Plain.new, Twice.new].map { |e| e.count(7) }
