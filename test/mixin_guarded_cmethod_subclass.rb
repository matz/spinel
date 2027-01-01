# An extend made behind a question about the class takes effect where it runs. The method its guard entry calls
# reads a class-level @ivar, so a subclass gets a copy of its own: the original is still called, and stays in the C.
module Store
  def values
    @values ||= {}
  end
end
class Base
  p superclass.respond_to?(:values)
  extend Store
  values[:a] = 1
end
class Child < Base
end
p Base.values, Child.values

# The same from a hook that calls a class macro on its includer.
module Configuration
  def self.included(base)
    base.extend(ClassMethods)
    base.add_config :store_dir
  end
  module ClassMethods
    def config_values
      @config_values ||= {}
    end
    def config_get(name)
      values = config_values
      return values[name] if values.key?(name) || !superclass.respond_to?(:config_get)
    end
    def add_config(name)
      define_singleton_method(name) do |value = nil|
        config_get(name)
      end
    end
  end
end
class Uploader
  include Configuration
end
class Photo < Uploader
  store_dir 'photos'
end
p Uploader.store_dir, Photo.store_dir
