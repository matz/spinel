# A method that makes a module of its block under a constant, as
# ActiveSupport::Concern's class_methods does: the call is the module's
# definition.

module Concern
  class MultipleIncludedBlocks < StandardError
    def initialize
      super "Cannot define multiple 'included' blocks for a Concern"
    end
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
        raise MultipleIncludedBlocks
      else
        @_included_block = block
      end
    else
      super
    end
  end

  def class_methods(&class_methods_module_definition)
    mod = const_defined?(:ClassMethods, false) ?
      const_get(:ClassMethods) :
      const_set(:ClassMethods, Module.new)

    mod.module_eval(&class_methods_module_definition)
  end
end

# The module is made
module Named
  extend Concern
  class_methods do
    def table = name.downcase + "s"
    def make(*args) = new(*args)
  end
  def hi = :hi
end

class User
  include Named
  def initialize(n = 0) = @n = n
  attr_reader :n
end

p User.table, User.make(3).n, User.new.hi
p Named::ClassMethods.instance_methods.sort
p((User.new.table rescue :none))

# The module the concern has is opened again, twice; a constant the block
# reads is the concern's, not the module's
module Scoped
  extend Concern
  LIMIT = :concern
  module ClassMethods
    LIMIT = :inner
    def written = :written
  end
  class_methods do
    def limit = LIMIT
    private
    def hidden = :hidden
  end
  class_methods do
    def shown = hidden
    def twice(x) = yield(x) * 2
  end
end

class Post
  include Scoped
end

p Post.written, Post.limit, Post.shown, Post.twice(4) { |v| v + 1 }
p((Post.hidden rescue :private))

# A concern in a concern, each with its own; a subclass; one in a namespace
module Outer
  module Tagged
    extend Concern
    include Named
    class_methods do
      def tags = [:tag, table]
    end
    included do
      def tagged = true
    end
  end

  class Item
    include Tagged
  end
  class Special < Item
  end
end

p Outer::Item.tags, Outer::Special.tags, Outer::Special.table, Outer::Item.new.tagged
p Outer::Tagged::ClassMethods.equal?(Named::ClassMethods), Outer::Tagged::ClassMethods.instance_methods

# A method of the same shape that is not a concern's
module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.class_eval(&blk)
  end
end

class Widget
  extend Builder
  helpers do
    def shout(s) = s.upcase
  end
  include Helpers
end

p Widget.new.shout("a"), Widget::Helpers.instance_methods
