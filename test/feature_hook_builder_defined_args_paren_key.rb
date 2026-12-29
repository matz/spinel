# A hook default `defined?(puts(...))` runs neither the call nor its
# arguments, and a hash key in parentheses, `{(1) => nil}`, is the same
# literal as `{1 => nil}`. Neither default runs, so the include goes on.
$log = []
def x = ($log << :x; Object.new)

module A
  def self.append_features(base, extra = defined?(puts(:unused))) = super(base)
  def a = :a
end

module B
  def self.append_features(base, extra = defined?(puts(x(1), :b, 2))) = super(base)
  def b = :b
end

module D
  def self.append_features(base, extra = {(1) => nil, ("s") => 2, ((:k)) => 3}) = super(base)
  def d = :d
end

C = Class.new { include A, B, D }
c = C.new
p [c.a, c.b, c.d]
S = Struct.new(:v) { include A, B, D }
s = S.new(1)
p [s.a, s.b, s.d]
class K; include A, B, D; end
k = K.new
p [k.a, k.b, k.d]
p $log
