# A block the module keeps in another ivar than the one the hook runs is never run by it: nothing is refused.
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
  def config(base = nil, &block) = (@_config_block = block if base.nil?)
  def prepended(base = nil, &block) = (@_prepended_block = block if base.nil?)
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
  prepended do
    def nope = 1
  end
  def hello = :hello
end

class Person
  include Greeter
end

p Person.new.hello

module Configured
  extend Concern
  config do
    def nope = 1
  end
  def configured = :configured
end
class Person
  include Configured
end
p Person.new.configured

module Sent
  extend Concern
  send(:prepended) do
    def nope = 1
  end
  __send__("config") do
    def nope = 1
  end
  def sent = :sent
end
class Person
  include Sent
end
p Person.new.sent, (Person.new.nope rescue $!.class)
