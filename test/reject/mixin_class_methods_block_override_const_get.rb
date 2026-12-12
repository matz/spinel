# Overriding const_get on the body class prevents DSL lowering.
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class C
  extend Builder
  module Helpers; end
  def self.const_get(name) = super
  helpers do
    def hi = :hi
  end
end
