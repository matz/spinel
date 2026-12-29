# Lexical Scope::Module shadows ::Module on the absent-constant branch and prevents lowering.
module Scope
  $called = false
  class Module
    def self.new
      $called = true
      ::Module.new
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
end
