# Exercises reordered register_includes (multi-level reverse-order module DAG
# and subclass-before-superclass reopening) and class-hash lookup with
# colliding leaf names across namespaces and spliced included hooks.

module MLeaf
  def chain
    "MLeaf>" + super
  end
end

module MMid
  def chain
    "MMid>" + super
  end
end

module MTop
  include MMid
  def chain
    "MTop>" + super
  end
end

# Reverse-order module DAG edge: MMid includes MLeaf after MTop included MMid.
module MMid
  include MLeaf
end

module MBaseMod
  def chain
    "MBaseMod>" + super
  end
end

class RootBase
  def chain
    "RootBase"
  end
end

class MidBase < RootBase
  def chain
    "MidBase>" + super
  end
end

class LeafChild < MidBase
  include MTop
end

# Reopen superclass after subclass already included MTop.
class MidBase
  include MBaseMod
end

# Colliding leaf class names across namespaces (same class_head leaf bucket).
class Node
  TAG = "root"
  def label
    TAG
  end
end

module A
  class Node
    TAG = "A"
    def label
      TAG
    end
  end

  module Inner
    class Node
      TAG = "A::Inner"
      def label
        TAG
      end
    end
  end

  class Sub < Node
    def sub_label
      "Sub(" + label + ")"
    end
  end
end

module B
  class Node
    TAG = "B"
    def label
      TAG
    end
  end

  class RootSub < ::Node
    def sub_label
      "RootSub(" + label + ")"
    end
  end
end

# Reopen colliding leaf classes across namespaces.
module A
  class Node
    def extra
      "extra:" + TAG
    end
  end
end

# Spliced included hook referencing colliding constant name under hook_cref.
HOOK_LOG = []

module HookMod
  class Node
    TAG = "HookMod"
  end

  module ClassMethods
    def from_hook
      Node::TAG
    end
  end

  def self.included(base)
    HOOK_LOG << Node::TAG
    base.extend(ClassMethods)
  end
end

module B
  class Host
    include HookMod
    def own_tag
      Node::TAG
    end
  end
end

puts LeafChild.new.chain
puts MidBase.new.chain
puts Node.new.label
puts A::Node.new.label
puts A::Node.new.extra
puts A::Inner::Node.new.label
puts B::Node.new.label
puts A::Sub.new.sub_label
puts B::RootSub.new.sub_label
h = B::Host.new
puts h.own_tag
puts B::Host.from_hook
puts HOOK_LOG.join(",")
