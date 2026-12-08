# A RUBY_ENGINE guard is folded beside a prepend into a singleton class
# (Active Model's attribute_methods.rb writes
# `base.singleton_class.prepend(ClassMethods)` in a `prepended` hook): a
# singleton class is never String, so String#== is as it is
class String
  def camelize = capitalize
  alias_method :camelcase, :camelize
end

module ClassMethods
  def tag = :tagged
end

module Tracked
  def self.prepended(base)
    base.singleton_class.prepend(ClassMethods)
  end
end

class Model
  prepend Tracked
end

class Object
  if RUBY_ENGINE == "spinel"
    def probe(name, &block)
      raise NotImplementedError, "probe #{name}"
    end
  else
    def probe(name, &block)
      singleton_class.send(:define_method, name) { |*a| super(*a) }
      block.call(self)
    end
  end
end

m = ARGV.empty? ? :respond_to? : :probe
p Model.tag, "ab".camelcase, Object.new.send(m, :x)
