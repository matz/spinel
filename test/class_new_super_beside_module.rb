# Class.new(A::B::Node) in a class with a superclass, beside a module of the same last name: the path's head is found by
# the namespaces around the call, ahead of what the superclass holds.
module Lib
  module XML
    class Node
      def initialize(n) = @n = n
      def name = @n
    end
  end
  module HTML5
    module Node
      def five = 5
    end
  end
end
module Lib
  class Case
    def ok = :ok
  end
  module XML
    class TestNode < Lib::Case
      MyNode = Class.new(Lib::XML::Node)
      def test_a
        k = Class.new(Lib::XML::Node)
        k.new("a").name
      end
      def test_b = Class.new(Node) { def x = 1 }.new("b").x
      def test_c = MyNode.new("c").name
    end
  end
end
t = Lib::XML::TestNode.new
p t.ok, t.test_a, t.test_b, t.test_c
class OtherBase
  class Node; def who = :base; end
end
module Other
  class Node; def who = :lib; end
  module Deep; module Node; end; end
  class Sub < OtherBase
    def a = Class.new(Node).new.who
    K = Class.new(Other::Node)
    def b = K.new.who
  end
end
p Other::Sub.new.a, Other::Sub.new.b
# ...and a class of the head's name in a namespace no ancestor is
module Parsers
  class Lib < OtherBase; end
end
class Lib::Case2 < Lib::Case
  M = Class.new(Lib::XML::Node)
end
p Lib::Case2::M.new("m").name
