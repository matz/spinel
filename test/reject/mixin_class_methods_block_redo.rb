# Block-level redo prevents lowering into a ModuleNode.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

$n = 0
class C
  extend Builder
  helpers do
    $n += 1
    redo if $n < 2
  end
end
