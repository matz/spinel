# include A, B runs each module's append_features and included, the last argument first.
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


module A
  extend Concern
  included do
    def x = :x
  end
end
module B
  extend Concern
  included do
    def y = :y
  end
end
class U
  include A, B
end
p U.new.x, U.new.y, U.ancestors.take(3)

class V; end
V.include A, B
p V.new.x, V.new.y, V.ancestors.take(3)

module C
  extend Concern
  include A, B
  included do
    def z = :z
  end
end
class W
  include C
end
p W.new.x, W.new.y, W.new.z, W.ancestors.take(4)

module Loud
  def self.append_features(base)
    puts "append Loud"
    super
  end

  def self.included(base) = puts("included Loud into #{base}")
end
module Quiet
  def self.append_features(base)
    puts "append Quiet"
    super
  end

  def self.included(base) = puts("included Quiet into #{base}")
end
module Bare; end
class Three
  include Loud, Bare, Quiet
end
p Three.ancestors.take(4)

# An argument that is no module opened before the call raises before any module is mixed in.
class Early
  begin
    include Nope, Loud
  rescue NameError
    puts "NameError"
  end
  begin
    include String, Loud
  rescue TypeError
    puts "TypeError"
  end
  begin
    prepend Nope, Quiet
  rescue NameError
    puts "NameError"
  end
  begin
    include Later, Quiet
  rescue NameError
    puts "NameError"
  end
end
module Later; end
p Early.include?(Loud), Early.include?(Quiet)

# A constant that holds an object may answer include itself, so the call stays one call.
class Builder
  def method_missing(name, *modules) = puts("#{name} #{modules.size}")
end
BUILDER = Builder.new
BUILDER.include(Loud, Quiet)
BUILDER.prepend(Loud, Quiet)

class Proxy < BasicObject
  def method_missing(name, *modules) = ::Kernel.puts("#{name} #{modules.size}")
end
PROXY = Proxy.new
PROXY.include(Loud, Quiet)

# A class or a module opened before the call takes each module.
class Target; end
Target.include(Loud, Quiet)
p Target.ancestors.take(3)
