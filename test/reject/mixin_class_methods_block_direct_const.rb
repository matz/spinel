# Direct integer constant Helpers = 42 on the receiver blocks DSL lowering.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.class_eval(&blk)
  end
end

class DirectInt
  Helpers = 42
  extend Builder
  helpers do
    def shout(s) = s.upcase
  end
end
