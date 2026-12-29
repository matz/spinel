# Block-level break inside an if/else prevents lowering into a ModuleNode.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class C
  extend Builder
  helpers do
    if ARGV.empty?
      break
    else
      puts :else
    end
    puts :wrong
  end
end
