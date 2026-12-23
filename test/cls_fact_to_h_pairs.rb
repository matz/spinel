class A; def foo = "A"; end
class B; def foo = "B"; end
h = [[:a, A.new], [:b, B.new]].to_h; h.each_value { |v| puts v.foo }
