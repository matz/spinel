class A < StandardError
  def initialize(m = "A-default") = super("A:#{m}")
end
class B < StandardError
  def self.exception(*a) = A.new(*a)
end
class C < A; attr_reader :h; def initialize(h) = (@h = h; super("C")); end
def build(k, *a) = k.exception(*a)
[A, B, ArgumentError].each do |k|
  e = build(k, "x")
  p [e.class, e.message]
end
p build(A).message
p build(C, {a: 1}).h
x = [A, B].map { |k| k.exception("w") }
p x.map(&:message)
begin
  raise build(A, "q")
rescue A => e
  p e.message
end
