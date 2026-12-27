require "delegate"
# A delegator around a delegator: the outer one hands each name it misses on
# to the inner one by the name, the inner one answers some by its own def and
# hands the rest on to the target, whose class has a method_missing of its own.
class Target
  def initialize(v) = @v = v
  def val = @v
  def add(x, by: 1) = @v + x * by
  def each_twice(n, scale: 1)
    yield n * scale
    yield n * scale + 1
    :done
  end
  def to_s = "Target(#{@v})"
  def ==(o) = o.is_a?(Target) && o.val == @v
  def method_missing(m, *a, **kw, &b)
    return "ghost #{m} #{a.inspect} #{kw.inspect} #{b ? b.call(1) : 0}" if m.to_s.start_with?("ghost")
    super
  end
  def respond_to_missing?(m, priv = false) = m.to_s.start_with?("ghost") || super
  private def secret = :secret
end
class Inner < SimpleDelegator
  def val = "inner #{__getobj__.val}"
  def twice(x) = x * 2
end
class Outer < SimpleDelegator; end

t = Target.new(3)
inner = Inner.new(t)
outer = Outer.new(inner)
[t, inner, outer].each do |o|
  p o.val
  p o.add(2)
  p o.add(2, by: 5)
  acc = []
  p o.each_twice(4, scale: 10) { |v| acc << v }
  p acc
  p o.to_s
  p o == Target.new(3)
  p o.ghost_a(1, k: 2) { |x| x + 40 }
  p o.method_missing(:ghost_b, 7)
  p o.respond_to?(:ghost_c)
  p o.respond_to?(:secret)
  begin
    o.secret
  rescue NoMethodError => e
    p [e.name, e.receiver.equal?(t), e.message]
  end
  begin
    o.nothing_here(1)
  rescue NoMethodError => e
    p [e.name, e.receiver.equal?(t), e.message]
  end
end
p outer.twice(21)
p inner.twice(4)
x = [t, inner, outer][ARGV.size + 2]
p x.frozen?
x.freeze
p x.frozen?, t.frozen?
