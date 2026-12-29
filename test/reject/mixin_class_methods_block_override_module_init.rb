# Overriding ::Module#initialize prevents lowering on the absent-constant branch.
class ::Module
  alias orig_init initialize
  def initialize(&b)
    orig_init(&b)
  end
end

module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class C
  extend Builder
  helpers do
    def hi = :hi
  end
end
