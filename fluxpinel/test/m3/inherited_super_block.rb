# A super with a block from an inherited hook prepended to a singleton class
# is the default hook, which takes the block and answers nil, as CRuby's does.

module ChildHook
  def inherited(child)
    super { }
    :hooked
  end
end

class Parent; end
Parent.singleton_class.prepend(ChildHook)
p Class.new(Parent).class
p defined?(Parent.inherited)

module PlainChildHook
  def inherited(child)
    super
    :plain
  end
end

class OtherParent; end
OtherParent.singleton_class.prepend(PlainChildHook)
p Class.new(OtherParent).class

class Direct
  def self.inherited(child) = super { }
end
p Class.new(Direct).class

module IncludeHook
  def included(base)
    super { puts :unexpected_yield }
  end
end

module Included
  singleton_class.prepend(IncludeHook)
end

class IncludesHook
  include Included
end
p IncludesHook.ancestors.include?(Included)
