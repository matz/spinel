# const_defined? with an inherit flag on self, in a class method or a class
# body: the class the call runs on answers, a subclass with its own constants.
class Base
  LIMIT = 1

  def self.own = const_defined?(:LIMIT, false)
  def self.own_self = self.const_defined?("LIMIT", nil)
  def self.any = const_defined?(:LIMIT, true)
  def self.pick(flag) = const_defined?("LIMIT", flag)
  def self.named(name) = const_defined?(name, false)
  def self.named_any(name) = const_defined?(name, true)
  def self.named_pick(name, flag) = const_defined?(name, flag)
  def self.wrong = const_defined?(:limit, false)

  def self.parser
    return Parser if self == Base
    const_defined?(:Parser, false) ? const_get(:Parser) : :none
  end

  class << self
    def meta = const_defined?(:LIMIT, false)
  end

  class Parser; end
end

class Plain < Base
  EXTRA = 2
  p const_defined?(:LIMIT, false), const_defined?(:LIMIT, true), const_defined?(:EXTRA, false)
end

class Own < Base
  p const_defined?(:LIMIT, false)
  LIMIT = 3
  p const_defined?(:LIMIT, false)
  class Parser; end
end

module Mod
  SIZE = 4
  def self.own(name) = const_defined?(name, false)
end

[Base, Plain, Own].each do |k|
  p [k, k.own, k.own_self, k.any, k.meta, k.pick(false), k.pick(true), k.pick(nil), k.pick(0)]
  p [k, k.named(:LIMIT), k.named(:EXTRA), k.named("LIMIT"), k.named(:String), k.named(:Nope)]
  p [k, k.named_any(:LIMIT), k.named_any(:EXTRA), k.named_pick(:LIMIT, false), k.named_pick(:LIMIT, true)]
  p k.parser
end
p Mod.own(:SIZE), Mod.own(:String)

begin
  Plain.wrong
rescue NameError => e
  p e.message
end

class Base
  def self.staged = const_defined?(:LIMIT, order)
  def self.order = (puts "flag"; false)
end
p Plain.staged
