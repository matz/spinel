# A hook with four other stored-block evals ahead of the one that runs the
# included block: refused.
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
    base.class_eval(&@empty1) if instance_variable_defined?(:@empty1)
    base.class_eval(&@empty2) if instance_variable_defined?(:@empty2)
    base.class_eval(&@empty3) if instance_variable_defined?(:@empty3)
    base.class_eval(&@empty4) if instance_variable_defined?(:@empty4)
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
