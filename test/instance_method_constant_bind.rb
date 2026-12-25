# A constant holding an UnboundMethod binds to an instance and calls; a
# nested constant, a class constant and a constant alias resolve it too.
class C
  def m(x) = x * 2
end

U = C.instance_method(:m)
p U.bind(C.new).call(3)
p U.bind_call(C.new, 4)

module NS
  class D
    def d(x) = x + 1
  end
  V = D.instance_method(:d)
end

p NS::V.bind(NS::D.new).call(5)
p NS::V.bind_call(NS::D.new, 6)

W = U
p W.bind(C.new).call(7)

class Holder
  X = C.instance_method(:m)
end
p Holder::X.bind(C.new).call(8)

module NS2
  class D
    def d(x) = x + 2
  end
end
NS2::V = NS2::D.instance_method(:d)
p NS2::V.bind(NS2::D.new).call(5)

p ::U.bind(C.new).call(9)
