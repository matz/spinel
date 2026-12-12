# Overriding module_eval on an existing constant module prevents DSL lowering.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class C
  extend Builder
  module Helpers
    def self.module_eval(&blk) = super
  end
  helpers do
    def hi = :hi
  end
end
