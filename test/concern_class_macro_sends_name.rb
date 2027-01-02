# A class macro a Concern's ClassMethods gives, called in the class body, whose blocks send a name they were given:
# the Concern's stored block puts a check beside computed sends, and the name stays the one the macro was called with.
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

module Configuration
  extend Concern

  module ClassMethods
    def config_values
      @config_values ||= {}
    end

    def add_config(name)
      define_singleton_method(name) { config_values[name] }
      define_singleton_method("#{name}=") { |v| config_values[name] = v }
      define_method(name) { self.class.public_send(name) }
      define_method("#{name}=") { |v| self.class.public_send("#{name}=", v) }
    end
  end
end

class Base
  include Configuration
  add_config :store_dir
  add_config :cache_dir
end

p Base.store_dir, Base.new.store_dir
Base.store_dir = "a"
p Base.store_dir, Base.new.store_dir, Base.cache_dir
Base.new.cache_dir = "b"
p Base.new.cache_dir, Base.store_dir

# The arguments after the name are still evaluated, once each and left to right.
module Calls
  extend Concern

  module ClassMethods
    def pair(a, b) = [a, b]

    def add_call(name, meth)
      define_method(meth) do
        log = []
        [self.class.public_send(name, (log << 1).size, (log << 2).size), log]
      end
    end
  end
end

class Caller
  include Calls
  add_call :pair, :call_pair
end

p Caller.new.call_pair

# A name a local holds is read at the call: its only write may not have run.
def held(flag)
  name = :upcase if flag
  "ok".public_send(name)
end

[false, true].each do |flag|
  p held(flag)
rescue TypeError => e
  puts e.class
end

# An argument put back is part of the program again: a bare name no method answers is a NameError.
module Reasons
  extend Concern

  module ClassMethods
    def add_reason(name, meth)
      define_method(meth) { self.class.public_send(name, missing_arg) }
    end
  end
end

class Reason
  def self.take(a) = a
  include Reasons
  def method_missing(n, *a) = super
  add_reason :take, :reason
end

begin
  Reason.new.reason
rescue NameError => e
  puts e.class
end
