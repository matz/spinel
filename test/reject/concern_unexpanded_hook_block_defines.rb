# A Concern whose append_features cannot be expanded (a dead text eval,
# named only by a Symbol, may define any name) runs its included block,
# which defines a method: refused, where it ran nothing and lost the method.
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
  included do
    def hi = :hi
  end
  def hello = :hello
end

class Person
  include Greeter
end

p Person.new.hi, Person.new.hello
