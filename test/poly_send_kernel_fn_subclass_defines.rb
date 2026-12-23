class A; end
class B < A; def puts(*a) = print("B:", *a, "\n"); end
[A.new, B.new].each { |o| o.send(:puts, "hi") }
