# The module's own catch, made by an alias, keeps the block: refused.
class Module
  def attr_reader_text(*syms)
    syms.each do |sym|
      class_eval(<<-EOS, __FILE__, __LINE__ + 1)
        def self.#{sym}
          @@#{sym}
        end
      EOS
    end
  end
  alias :cattr_reader_text :attr_reader_text

  def attr_pair_text(*syms)
    attr_reader_text(*syms)
  end
end
p Module.method_defined?(:attr_reader_text), Class.new.respond_to?(:attr_pair_text)
module Concern
  def append_features(base)
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    super
  end

  def included(base = nil, &block)
    @_included_block = block if base.nil?
  end
end

module Greeter
  extend Concern
  def self.keep(*args, &block) = (@_included_block = block)
  singleton_class.alias_method :catch, :keep
  self.catch(:q) do
    def hi = :hi
  end
  def hello = :hello
end

class Person
  include Greeter
end

p Person.new.hi, Person.new.hello
