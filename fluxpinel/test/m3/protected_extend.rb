# A protected method of a module that a class extends: a call with a
# receiver reaches it from a method of the class itself, of a subclass
# and of the module, and not from outside.

module ClassMethods
  def define_it
    [self].each { |target| target.set_it(1) }
    set_it(2)
    self.set_it(3)
  end

  def on(other) = other.set_it(4)

  protected

  def set_it(v) = puts("set #{v} #{self}")
end

module Deeper
  include ClassMethods
end

class Record; extend ClassMethods; end
class Sub < Record; end
class Deep; extend Deeper; end
class Other; end

Record.define_it
Sub.define_it
Deep.define_it
Record.on(Sub)
Sub.on(Record)
Deep.on(Record)
p(begin; Record.set_it(5); rescue NoMethodError => e; e.message; end)
p(begin; Record.on(Other); rescue NoMethodError => e; e.message; end)
class Other
  def self.try = Record.set_it(6)
end
p(begin; Other.try; rescue NoMethodError => e; e.message; end)
p(begin; Record.new.instance_eval { Record.set_it(7) }; rescue NoMethodError => e; e.message; end)
p Record.respond_to?(:set_it), Record.respond_to?(:set_it, true), Record.send(:set_it, 8)

module Single
  class << self
    protected

    def secret = :secret
  end
end
class Ext
  extend Single
  def self.call = Single.secret
end
p(begin; Ext.call; rescue NoMethodError => e; e.message; end)
