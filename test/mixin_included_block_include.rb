# A concern mixes another in inside its included block: the block runs as the including class's, so the class
# gets the other concern's methods, and the module itself does not.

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


module Logging
  extend Concern
  def log_at(level) = yield(level)
end

module Silence
  extend Concern
  included do
    include Logging
  end
  def silence(severity = 3)
    log_at(severity) { |l| l + 1 }
  end
end

class Proxy
  include Silence
end

class Other
  include Silence
  def log_at(level) = yield(level * 10)
end

p Proxy.new.silence
p Other.new.silence
p Proxy.include?(Logging), Other.include?(Logging), Silence.include?(Logging)
