# Overriding ::Module.new prevents lowering on the absent-constant branch.
class ::Module
  class << self
    alias orig_new new
    def new(&b)
      orig_new(&b)
    end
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
