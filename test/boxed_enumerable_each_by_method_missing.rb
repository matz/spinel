# Enumerable's methods on a boxed value of a class whose each only
# method_missing answers: the methods are there and walk through the hook.
class Pairs
  include Enumerable
  def method_missing(n, *a, &b)
    if n == :each
      b.call(1)
      b.call(3)
      self
    else
      super
    end
  end
  def respond_to_missing?(n, p = false) = n == :each || super
end
x = [Pairs.new, 1][0]
p x.map { |v| v }
p x.select(&:odd?), x.include?(3), x.sort.reverse, x.sum
p x.to_a, x.min
p((x.nope rescue $!.class))
y = [Pairs.new, "s"][0]
p y.count, y.first
