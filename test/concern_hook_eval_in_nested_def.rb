# An unexpanded hook whose only eval of a stored block is in a nested def runs no block, so nothing is refused.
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
  def append_features(base, extra = nil)
    def self.unused = instance_eval(&@_included_block)
    super(base)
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

p Person.new.hello
