# A class macro a Concern's included block calls defines its methods in each
# includer. The block as written is only stored, so it is no caller of the macro.
module Concern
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
          raise "Cannot define multiple 'included' blocks for a Concern"
        end
      else
        @_included_block = block
      end
    else
      super
    end
  end
end

module Naming
  extend Concern

  included do
    add_name :label
  end

  module ClassMethods
    def add_name(name)
      define_singleton_method(name) { name }
      define_method(name) { name }
    end
  end
end

module Configuration
  extend Concern
  include Naming

  included do
    add_config :store_dir
    add_config :cache_dir
  end

  module ClassMethods
    def config_values
      @config_values ||= {}
    end

    def add_config(name)
      define_singleton_method(name) { config_values[name] }
      define_singleton_method("#{name}=") { |value| config_values[name] = value }
      define_method(name) { "instance #{name}" }
    end
  end
end

class Uploader
  include Configuration
end

class Avatar
  include Configuration
end

p Uploader.store_dir, Avatar.cache_dir
Uploader.store_dir = "a"
Avatar.cache_dir = "b"
p Uploader.store_dir, Avatar.store_dir, Avatar.cache_dir
p Uploader.new.store_dir, Avatar.new.cache_dir
p Uploader.label, Avatar.new.label

# reading an object's own ivars by name is no read of the block
class Record
  def initialize
    @id = 1
  end

  def to_a = instance_variables.map { |name| instance_variable_get(name) }
end
p Record.new.to_a
