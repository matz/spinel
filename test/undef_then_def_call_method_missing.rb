class A
  def hi(*) = :a
  def method_missing(n, *a) = [:mm, n, a]
end
class A
  undef hi
end
def call_it(o) = o.hi(1)
p call_it(A.new)
