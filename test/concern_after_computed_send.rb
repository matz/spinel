# A computed send to a new object does not stop an include hook's expansion.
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

class P
  include G
end

%i[u missing].each { |m| p((P.new.public_send(m) rescue $!.class)) }

class Q
  include G
end
p Q.new.u

# ...and where the superclass is written Object or is the program's own
class O < Object
  include G
end
class B; end
class N < B
  include G
end
%i[u].each { |m| p O.new.public_send(m), N.new.public_send(m) }
class R
  include G
end
p R.new.u
