# A method whose block parameter a block of its body reads, where that
# block runs as a proc of its own (a map over an Enumerable class whose
# each forwards to an ivar): the call is not spliced, as the splice has
# no cell for the block parameter, and runs with its block as a proc
class Chain
  include Enumerable
  attr_reader :items
  def initialize = @list = []
  def each(&blk) = @list.each(&blk)
  def copy_from(other) = @list = other.items
  def add(x) = @list << x
end
class User
  def initialize(chain) = @chain = chain
  def called(&b) = @chain.map { |x| b.call(x) }
  def kept(&b) = @chain.select { |x| b.(x) }
end
a = Chain.new
c = Chain.new
c.copy_from(a)
begin
  p User.new(c).called { |k| k.to_s }
rescue NoMethodError => e
  p e.class
end
d = Chain.new
d.add(1); d.add(2); d.add(3)
u = User.new(d)
p u.called { |k| k * 10 }
p u.kept { |k| k.odd? }
p d.map { |k| k + 1 }
p d.select { |k| k > 1 }
