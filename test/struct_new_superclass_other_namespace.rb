module Ns1
  class Foo < Struct; end
end
module Ns2
  class Foo < Struct.new(:a)
    def hi = "hi #{a}"
  end
end
W = Ns2::Foo.new(6)
p W, W.class
puts W.hi
