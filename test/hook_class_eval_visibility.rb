# a bare visibility word in a hook's class_eval block, or in a concern's
# included block, stays in the block: the includer's own methods keep theirs
module Concern
  def self.extended(base) = base.instance_variable_set(:@_dependencies, [])
  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include dep }
      super
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end
  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

module Hooked
  def self.included(b)
    b.class_eval do
      private
      attr_reader :secret
      def z = 1
      public
      def u = 2
    end
  end
end

module Concerned
  extend Concern
  included do
    private
    define_method(:hidden) { 3 }
    def y = 4
  end
end

class P
  include Hooked
  include Concerned
  def o = 5
end

p P.new.u, P.new.o
p((P.new.z rescue $!.name))
p((P.new.y rescue $!.name))
p((P.new.secret rescue $!.name))
p((P.new.hidden rescue $!.name))
p P.private_method_defined?(:z), P.public_method_defined?(:o)

# the includer's own private section does not reach into the block
module Plain
  def self.included(b)
    b.class_eval do
      private
      def a = 6
      public
      def b = 7
    end
  end
end

class R
  private
  include Plain
  def c = 8
end

p R.new.b
p((R.new.a rescue $!.name))
p((R.new.c rescue $!.name))
