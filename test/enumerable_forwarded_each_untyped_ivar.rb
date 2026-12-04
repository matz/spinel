# An each that forwards its block to an @ivar Array (`@items.each(&block)`)
# whose type is not known when the forward is rewritten, because another
# write takes the value of a call (`@items = other.items`): Enumerable over
# that each yields the elements, and the caller's block keeps its own self,
# yield, break, next and return
class Cb
  attr_reader :kind
  def initialize(kind) = @kind = kind
  def matches?(kind) = @kind == kind
end

class Chain
  include Enumerable
  attr_reader :items
  def initialize = @items = []
  def each(&block) = @items.each(&block)
  def copy_from(other) = @items = other.items
end

class User
  def initialize(chain)
    @chain = chain
    @want = :b
  end

  def kinds = @chain.map { |x| [x.kind, x.matches?(@want)] }
  def labels = @chain.map { |x| label(x) }
  def first_b = @chain.find { |x| x.matches?(@want) }&.kind
  def counted = @chain.count { |x| x.matches?(@want) }
  def broke = @chain.each { |x| break x.kind if x.matches?(@want) }
  def skipped = @chain.select { |x| next false if x.matches?(:a); true }.map(&:kind)
  def nested = @chain.map { |x| @chain.map { |y| [x.kind, y.kind] } }
  def collide = @chain.map { |block| block.kind }

  def ret_b
    @chain.each { |x| return x.kind if x.matches?(@want) }
    :none
  end

  private

  def label(x) = "#{self.class}:#{x.kind}"
end

c = Chain.new
c.items << Cb.new(:a) << Cb.new(:b) << Cb.new(:c)
u = User.new(c)
p u.kinds
p u.labels
p u.first_b
p u.counted
p u.broke
p u.skipped
p u.nested
p u.collide
p u.ret_b
p c.map { |x| x.class }
p c.first.kind
p c.first(2).map(&:kind)
p c.select { |x| x.matches?(:b) }.size
p c.each_slice(2).map { |s| s.map(&:kind) }
p c.inject(0) { |s, x| s + x.kind.size }
p c.zip([1, 2, 3]).map { |x, n| [x.kind, n] }
p c.each { |x| x }.size
d = Chain.new
d.copy_from(c)
p d.map(&:kind)
