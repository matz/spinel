# Block-level break inside begin/ensure prevents lowering into a ModuleNode.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class C
  extend Builder
  helpers do
    begin
      break
    ensure
      puts :ensured
    end
    puts :wrong
  end
end
