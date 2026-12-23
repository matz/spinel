# A method_missing(method, ...) that hands `...` to public_send, send or
# __send__ passes its caller's keywords and block on with the positional
# arguments.
class Target
  def hi(a = 1, b = 2) = [a, b]
  def kw(x, y: 0) = [x, y]
  def blk = yield(5)
  def none = :none
  def one(x) = x
  def method_missing(n, *a, **k, &b) = n == :ghost ? [:ghost, a, k, b && b.call] : super
  def respond_to_missing?(n, p = false) = n == :ghost || super
end
class Proxy
  def initialize(t) = @t = t
  def method_missing(method, ...) = @t.public_send(method, ...)
  def respond_to_missing?(n, p = false) = @t.respond_to?(n, p) || super
end
class Sender
  def initialize(t) = @t = t
  def method_missing(method, ...) = @t.send(method, ...)
end
class Under
  def initialize(t) = @t = t
  def method_missing(method, ...)
    @t.__send__(method, ...)
  end
end
pr = Proxy.new(Target.new)
p pr.hi, pr.hi(3), pr.hi(3, 4), pr.none, pr.one(1), pr.one({ z: 1 })
p pr.kw(1, y: 2), pr.kw(1)
p(pr.blk { |v| v * 2 })
p pr.ghost, pr.ghost(1, k: 2), pr.ghost { 3 }
p pr.respond_to?(:hi), pr.respond_to?(:ghost), pr.respond_to?(:nope)
begin; pr.nope; rescue NoMethodError => e; p e.name; end
begin; pr.one; rescue ArgumentError => e; p e.message; end
[Sender, Under].each do |k|
  s = k.new(Target.new)
  p s.hi, s.hi(3, 4), s.none, s.kw(1, y: 2), s.kw(1)
  p(s.blk { |v| v * 3 })
  p s.ghost(1, k: 2), s.ghost { 4 }
end
