class A
  attr_accessor :x
end
class B < A
  alias z x
  alias z= x=
end
class C < B
end
class D < B
  attr_accessor :x
end
p B.instance_method(:x) == B.instance_method(:z)
p B.instance_method(:x).hash == B.instance_method(:z).hash
p C.instance_method(:x=) == C.instance_method(:z=)
p C.instance_method(:x).hash == C.instance_method(:z).hash
p C.instance_method(:x) == C.instance_method(:z=)
p D.instance_method(:x) == D.instance_method(:z)
c = C.new
p c.method(:x) == c.method(:z)
p c.method(:x=) == c.method(:z=)
