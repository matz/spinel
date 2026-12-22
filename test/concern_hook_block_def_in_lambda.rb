# A def in a lambda, proc or define_method body stands whether or not the
# included block runs: the program runs.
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
    -> { def hi = :hi }.call
    f = lambda { def local = :local }
    f.call
    proc { def made = :made }.call
    @kept = -> { def kept = :kept }
    define_method(:later) { def inner = :inner }
    -> { def last = :last }
  end
  def hello = :hello
end

class Person
  include Greeter
end

p Person.new.hi, Person.new.local, Person.new.made, Person.new.hello
