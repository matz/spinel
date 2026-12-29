# Nested constant paths (relative and rooted), autoload registration inside
# nested modules, constant aliases, class-valued helpers and reopened core
# methods resolve and run identically to CRuby.
$LOAD_PATH.unshift File.join(__dir__, "nested_const_paths_autoload_reopen")
require "ncp_kit"

class Integer
  def ncp_double
    self + self
  end

  def ncp_quad
    ncp_double + ncp_double
  end
end

class String
  def ncp_wrap
    "[#{self}]"
  end
end

module NcpKit
  module Inner
    class Leaf
      attr_reader :tag

      def initialize(tag)
        @tag = tag
      end
    end

    class SubLeaf < ::NcpKit::Inner::Leaf
      def label
        "sub:#{@tag}"
      end
    end
  end
end

module ::NcpKit::Inner
  class Leaf
    def label
      "leaf:#{@tag}"
    end
  end
end

NcpAlias = NcpKit

def pick_leaf_class(flag)
  flag ? NcpKit::Inner::Leaf : ::NcpKit::Inner::SubLeaf
end

p NcpKit::Inner::Lazy.value
p ::NcpKit::Inner::RootLazy.value
p NcpAlias::Inner::Leaf.new("ok").label
p pick_leaf_class(true).new("a").label
p pick_leaf_class(false).new("b").label
p 7.ncp_quad
p "hi".ncp_wrap
