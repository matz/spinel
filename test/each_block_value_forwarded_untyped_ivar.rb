# An each that uses its block as a value (`return to_enum(:each) unless
# block`) and forwards it to an @ivar Array whose type is not known when
# the forward is rewritten, because another write takes the value of a
# call (`@items = other.items`): the call hands the block to the Array's
# each, where it raised NotImplementedError
class Cb
  attr_reader :kind
  def initialize(kind) = @kind = kind
  def matches?(kind) = @kind == kind
end

class Chain
  include Enumerable
  attr_reader :items
  def initialize = @items = []
  def each(&block)
    return to_enum(:each) unless block
    @items.each(&block)
    self
  end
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
p c.each { |x| x }.class
p c.each.next.kind
p c.each.with_index.map { |x, i| [x.kind, i] }
d = Chain.new
d.copy_from(c)
p d.map(&:kind)

class Pack
  include Enumerable
  def initialize(*xs) = @xs = xs
  def xs = @xs
  def each(&block)
    return enum_for(:each) unless block_given?
    @xs.each(&block)
  end
  def copy_from(other) = @xs = other.xs
end

pk = Pack.new(3, 1, 2)
p pk.each { |x| x }
p pk.sort
p pk.map { |x| x * 10 }
p pk.each.next

# the forwarded call's value: map behind a block test, each as the last
# expression, and the guard forms that leave the block never nil
class Box
  include Enumerable
  attr_reader :items
  def initialize = @items = []

  def each(&block)
    return to_enum(:each) unless block
    @items.each(&block)
  end

  def mapit(&block) = block ? @items.map(&block) : :noblk
  def copy_from(o) = @items = o.items

  def picked(&block)
    return [] if block.nil?
    @items.select(&block)
  end

  def walked(&block)
    return :none unless block_given?
    @items.each(&block)
  end
end

bx = Box.new
bx.items << 3 << 1 << 2
cx = Box.new
cx.copy_from(bx)
p cx.mapit { |x| x * 2 }
p cx.mapit(&->(x) { x * 2 })
p cx.mapit(&:to_s)
p cx.mapit
p cx.each { |x| x }
p cx.select { |x| x > 1 }
p cx.picked { |x| x < 3 }
p cx.picked
p cx.walked { |x| x }
p cx.walked

# a forward with a positional argument is Array#each's own call, an
# ArgumentError; and `block&.nil?` is no test of a missing block, so a
# call with a block runs as written
class Odd
  attr_reader :items
  def initialize = @items = []
  def copy_from(o) = @items = o.items
  def with_arg(&block)
    return :none unless block
    @items.each(1, &block)
  end

  def safe(&block)
    return [] if block&.nil?
    @items.map(&block)
  end
end

od = Odd.new
od.items << 1 << 2
od2 = Odd.new
od2.copy_from(od)
begin
  od2.with_arg { |x| x }
rescue ArgumentError => e
  p e.class
end
p od2.safe { |x| x * 2 }
