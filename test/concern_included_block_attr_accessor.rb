# Accessors and a bare private in a Concern's included block are the includer's, not the concern's.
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
end

module Named
  extend Concern
  included do
    attr_accessor :a
    attr_reader :r
    attr_writer :w
  end
  def set_r(v) = (@r = v)
  def get_w = @w
end
class One
  include Named
end
class Two
  include Named
end
class Sub < One; end
class Never; end

u = One.new
u.a = 1
u.set_r(2)
u.w = 3
p [u.a, u.r, u.get_w]
v = Two.new
v.a = 4
p [v.a, v.r, u.a]
p Sub.new.respond_to?(:a=)
p Never.new.respond_to?(:a), Never.method_defined?(:a), Named.method_defined?(:a)
p One.instance_methods(false).sort

module Hidden
  extend Concern
  included do
    private

    attr_accessor :s

    def t = :t
  end
  def use
    self.s = 5
    [s, t]
  end
end
class Priv
  include Hidden
end
p Priv.new.use
p Priv.new.respond_to?(:s), Priv.new.respond_to?(:t), Priv.new.respond_to?(:use)

module Inner
  extend Concern
  included do
    attr_accessor :i
    def d = i
  end
end
module Outer
  extend Concern
  include Inner
  included do
    def e = :e
  end
end
class Nested
  include Outer
end
n = Nested.new
n.i = 6
p [n.i, n.d, n.e]

# The includer's accessor answers ahead of a module's method of its name.
module ReadWrite
  extend Concern
  included do
    attr_accessor :a
  end
  def a = :mod
end
class OverDef
  include ReadWrite
end
o = OverDef.new
o.a = 5
p o.a

module ReadOnly
  extend Concern
  included do
    attr_reader :a
  end
  def a = :mod
end
class OverDefReader
  include ReadOnly
end
p OverDefReader.new.a

module WriteDef
  extend Concern
  included do
    attr_accessor :a
  end
  def a=(v)
    @a = [v]
  end
end
class OverDefWriter
  include WriteDef
end
o = OverDefWriter.new
o.a = 5
p o.a

module Plain
  extend Concern
  included do
    attr_accessor :a
  end
end
module Other
  def a = :other
end
class OtherFirst
  include Other
  include Plain
end
o = OtherFirst.new
o.a = 5
p o.a
class OtherLater
  include Plain
  include Other
end
o = OtherLater.new
o.a = 6
p o.a

module Wrap
  def a = [:wrap, super]
end
class Prepended
  include Plain
  prepend Wrap
end
o = Prepended.new
o.a = 7
p o.a

class Parent
  attr_accessor :a
end
class Child < Parent
  include Other
end
o = Child.new
o.a = 8
p o.a

class Block
  include Other
  class_eval { attr_accessor :a }
end
o = Block.new
o.a = 9
p o.a
