# Class.new(A::B::Node) where a required file defines the class, beside a module of the same last name.
require_relative "class_new_super_of_required_file_lib/node"
module Lib
  module XML
    class Base; end
    class TestNode < Base
      MyNode = Class.new(Lib::XML::Node)
      def test = Class.new(Lib::XML::Node) { def two = name * 2 }.new("b").two
    end
  end
end
p Lib::XML::TestNode::MyNode.new("a").name, Lib::XML::TestNode.new.test
