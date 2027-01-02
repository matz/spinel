# The block a concern keeps and runs on the class that includes it calls the
# methods of ClassMethods: the block as written, whose self is the module, was
# refused, although only its copy in the class runs.
module Concern
  class MultipleIncludedBlocks < StandardError
    def initialize = super("Cannot define multiple 'included' blocks for a Concern")
  end
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end
  def included(base = nil, &block)
    if base.nil?
      if instance_variable_defined?(:@_included_block)
        if @_included_block.source_location != block.source_location
          raise MultipleIncludedBlocks
        end
      else
        @_included_block = block
      end
    else
      super
    end
  end
  def class_methods(&class_methods_module_definition)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&class_methods_module_definition)
  end
end
module Ident; extend Concern
  module ClassMethods; attr_accessor :gid_app; def find_app = gid_app || :g; def setup(k, v: 1) = (@opts = [k, v, name]); def opts = @opts; end
  included do
    self.gid_app = nil
    setup(:a, v: 2)
    attr_reader :q
    def own = self.class.opts
  end
  def id_app = self.class.find_app
end
class Item; include Ident; end
class It2; include Ident; self.gid_app = :own; end
p Item.new.id_app, It2.new.id_app, Item.opts, It2.opts, Item.new.own, It2.new.q

# a plain hook of the same shape
module Keep
  def append_features(base)
    super
    base.extend const_get(:ClassMethods)
    base.class_eval(&@blk)
  end
  def on_include(&block) = @blk = block
end
module Named
  extend Keep
  module ClassMethods; attr_accessor :label; end
  on_include { self.label = "n" * 2 }
end
class Tag; include Named; end
class Sub < Tag; end
p Tag.label, Sub.label, Tag.new.is_a?(Named)
