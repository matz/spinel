# a method_missing that sends on the name it is handed reaches the methods the
# program calls by name, however the name is written, and what those call
class Target
  def plain = :plain
  def by_send(a) = [:by_send, a]
  def by_var = :by_var
  def by_method(a) = a + 1
  def by_missing = :by_missing
  def by_symbol_block = :by_symbol_block
  def with_block = yield(3)
  def outer = inner_one + inner_two
  def inner_one = [helper_a]
  def inner_two = [self].map(&:helper_b)
  def helper_a = :a
  def helper_b = send(:helper_c)
  def helper_c = [1, 2].inject(:+)
  def via_op = Money.new(2) + Money.new(3)
  def summed = [Money.new(1), Money.new(4)].inject(:+)
  def each_pair_of
    return to_enum(:each_pair_of) unless block_given?
    yield 1
    yield 2
  end
  def text = "#{Money.new(9)}"
  attr_accessor :slot
  def never = Unused.new.never_too
end
class Unused
  def never_too = :never
end
class Money
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = Money.new(@n + o.n)
  def to_s = "$#{@n}"
end
class Forward
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    if @t.respond_to?(name)
      @t.__send__(name, *args, &blk)
    else
      super
    end
  end
  def respond_to_missing?(name, priv = false) = @t.respond_to?(name, priv)
end
class Twice < Forward
  def method_missing(name, *args, &blk) = [super, 2]
end

d = Forward.new(Target.new)
p d.plain, d.with_block { |x| x * 2 }, d.outer
p d.via_op.n, d.summed.n, d.text
p d.each_pair_of.to_a
d.slot = 5
p d.slot
p d.public_send(:by_send, 1), d.__send__(%w[by_var plain][ARGV.size].to_sym)
p d.method(:by_method).call(4)
nm = [:by_missing, :plain][ARGV.size]
p d.method_missing(nm)
p Twice.new(Target.new).plain
p Forward.new(Forward.new(Target.new)).outer
p d.respond_to?(:plain), d.respond_to?(:nothing)
begin
  d.nothing
rescue NoMethodError => e
  p e.name
end
