# A private `new` with method_missing may give a module.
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

module G
  extend Concern
  included do
    def u = 2
  end
end

def G.reset = @_included_block = proc {}
class K
  def self.method_missing(n, *) = G
  private_class_method :new
end
%i[reset].each { |m| K.new.public_send(m) rescue p $!.class }
class P
  include G
end
class Q
  include G
end
p((Q.new.u rescue $!.class))
