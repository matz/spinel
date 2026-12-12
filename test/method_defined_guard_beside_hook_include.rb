# A mixin hook that includes a module in the class it fires on: a method body
# that may run before a class body's method_defined? guard, which reaches only
# the hook module's includers, none of them the guarded class or its superclass
module Level
  def level = @level || :info
  def level=(v)
    @level = v
  end
end

module Silence
  module ClassMethods
    def silencer = true
  end

  def self.included(base)
    base.extend(ClassMethods)
    base.class_eval do
      include Level unless include?(Level)
    end
  end

  def silence
    old = level
    self.level = :error
    yield self
  ensure
    self.level = old
  end
end

module Tagged
  def self.prepended(base)
    base.include Level
  end
end

class Logger
  include Silence

  # (Ruby fires the inherited hook as a class is made: not an explicit call)
  def self.inherited(sub)
    super
  end
end

LogError = Class.new(Logger)

class BroadcastLogger < Logger
  prepend Tagged
end

class Table < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)
  alias_method :regular_reader, :[] unless method_defined?(:regular_reader)

  def store_name(k, v)
    regular_writer(k.to_s, v)
  end

  def fetch_name(k) = regular_reader(k.to_s)
end

# (a send whose name the run decides, in a method no call before the guard
# reaches, cannot mix the hook module in ahead of it)
class Proxy
  def initialize(target)
    @target = target
  end

  def forward(m, *args) = @target.__send__(m, *args)
end

t = Table.new
t.store_name(:a, 1)
t.store_name("b", 2)
p t.fetch_name(:a)
p t.fetch_name(:b)
p Table.method_defined?(:regular_writer)
l = BroadcastLogger.new
p Logger.silencer
p l.level
l.silence { |x| p x.level }
p l.level
p Logger.include?(Level)
p Proxy.new(t).forward(:fetch_name, :b)
