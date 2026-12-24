class A; end
l = -> { A.method_defined?(:s) }
p l.call
class A; def s = 1; end
p l.call
3.times do |i|
  p(A.method_defined?(:r))
  class A; def r = 1; end
end
