# A block given to a call that does not keep it is not the hook's to run: nothing is refused.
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
  [1].each do |z|
    def zed = :zed
  end
  def hello = zed
end

class Person
  include Greeter
end

p Person.new.hello

module Returned
  extend Concern
  def self.reg(&block) = block
  reg do
    def nope = 1
  end
  def returned = :returned
end
class Person
  include Returned
end
p Person.new.returned
