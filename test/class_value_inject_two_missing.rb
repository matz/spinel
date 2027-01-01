# the same where an object answers by method_missing
class Own
  def self.inject(*a) = [a, yield(1, 2)]
end
class Proxy
  def initialize(t) = @t = t
  def respond_to_missing?(*) = true
  def method_missing(n, *a, &b)
    b ? [n, a, b.call(3, 4)] : [n, a, :lost]
  end
end
def fold(t) = t.inject(10, :+) { |a, b| a * b }
def splat(t, a) = t.inject(*a) { |x, y| x * y }
[Proxy.new(1), [1, 2], Own].each { |t| p fold(t) }
p splat(Proxy.new(1), [1, :+]), splat([1, 2], [1, :+]), splat(Own, [1, :+])
p splat(Proxy.new(1), [1, 2, 3])
