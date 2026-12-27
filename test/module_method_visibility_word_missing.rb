# A protected word beside a method_missing is left alone, and an allowed call
# reaches the method.
module H; def guard = protected(:b); end
class C
  extend H
  def b = :b
  def same(o) = o.b == b
  def method_missing(n, *a) = [:mm, n]
  def respond_to_missing?(*) = false
end
C.guard
p C.new.same(C.new)
