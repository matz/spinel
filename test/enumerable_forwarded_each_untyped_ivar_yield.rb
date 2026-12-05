# Enumerable over an each that forwards its block to an @ivar Array typed
# after the forward is rewritten (`@items = other.items`): a yield, or a
# call of the method's block parameter, inside the caller's block runs
# the caller's own block
class Cb
  attr_reader :kind
  def initialize(kind) = @kind = kind
end

class Chain
  include Enumerable
  attr_reader :items
  def initialize = @items = []
  def each(&block) = @items.each(&block)
  def copy_from(other) = @items = other.items
end

class User
  def initialize(chain) = @chain = chain
  def mapped = @chain.map { |x| yield(x.kind) }
  def called(&b) = @chain.map { |x| b.call(x.kind) }
  def picked = @chain.select { |x| yield(x.kind) }.map(&:kind)
  def found = @chain.find { |x| yield(x.kind) }&.kind
  def counted = @chain.count { |x| yield(x.kind) }
  def walked = @chain.each { |x| yield(x.kind) }
  def outer = mapped { |k| yield(k) }
end

a = Chain.new
a.items << Cb.new(:a) << Cb.new(:b) << Cb.new(:c)
c = Chain.new
c.copy_from(a)
u = User.new(c)
p u.mapped { |*k| k }
p u.called { |k| k.to_s }
p u.picked { |k| k != :b }
p u.found { |k| k == :b }
p u.counted { |k| k != :a }
u.walked { |k| p k }
p u.outer { |k| k.to_s * 2 }
