# include calls append_features and prepend calls prepend_features of the
# module, then the included or prepended hook; the builtin one does the
# inclusion

module Concern
  def append_features(base)
    return false if base < self
    super
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

module ThreadSafeLevel
  def log_at(level)
    old = @level
    @level = level
    yield
  ensure
    @level = old
  end
end

module Silence
  extend Concern
  included do
    include ThreadSafeLevel
  end

  def silence(severity = 1) = log_at(severity) { yield self }
end

class Lg
  include Silence
  attr_reader :level
end
p Lg.include?(ThreadSafeLevel), Lg.include?(Silence)
l = Lg.new
p l.log_at(1) { :in }
p l.silence { |x| x.level }
p l.level
p Lg.ancestors.take(3)

# a module whose append_features does not call super is not included
module Gate
  def self.append_features(base)
    puts "append_features #{base}"
  end

  def self.included(base) = puts("included #{base}")
  def gated = :gated
end
class UsesGate
  include Gate
end
p UsesGate.include?(Gate), UsesGate.new.respond_to?(:gated)

# a direct call includes the module
module Direct
  def direct = :direct
end
class Target; end
p Direct.send(:append_features, Target).equal?(Direct)
p Target.new.direct, Target.include?(Direct)

# prepend_features
module Pre
  def self.prepend_features(base)
    puts "prepend_features #{base}"
    super
  end

  def self.prepended(base) = puts("prepended #{base}")
  def name = "pre-#{super}"
end
class Named
  def name = "named"
  prepend Pre
end
p Named.new.name, Named.ancestors.first(2)

# each module of include, last first
module A
  def self.append_features(base)
    puts "A #{base}"
    super
  end
end
module B
  def self.append_features(base)
    puts "B #{base}"
    super
  end
end
class Both
  include A, B
end
p Both.ancestors.take(3)

# the argument is a Class or Module
[:append_features, :prepend_features].each do |m|
  begin
    Module.new.send(m, 5)
  rescue TypeError => e
    p e.message
  end
end

# a frozen class raises FrozenError and stays as it was
module FrozenFeat; end
[:append_features, :prepend_features].each do |sym|
  fc = Class.new.freeze
  begin
    FrozenFeat.send(sym, fc)
  rescue => e
    p e.class
  end
  p fc.ancestors.include?(FrozenFeat)
end
begin
  Class.new.freeze.include(FrozenFeat)
rescue => e
  p e.class
end
module FreezeFirst
  def self.append_features(base)
    base.freeze
    super
  end
end
fc = Class.new
begin
  fc.include(FreezeFirst)
rescue => e
  p e.class
end
p fc.ancestors.include?(FreezeFirst)

# include in a singleton class body calls append_features
module MetaFeat
  def self.append_features(base)
    puts "append_features #{base.singleton_class?}"
    super
  end
  def self.included(base) = puts("included")
end
module MetaSkip
  def self.append_features(base) = puts("skip")
end
class MetaHost
  class << self
    include MetaFeat
    include MetaSkip
  end
end
p MetaHost.singleton_class.include?(MetaFeat), MetaHost.singleton_class.include?(MetaSkip)

# each argument is checked before a hook runs
module RecFeat
  def self.append_features(base) = puts("append_features")
  def self.prepend_features(base) = puts("prepend_features")
end
[:include, :prepend, :extend].each do |m|
  [5, String].each do |bad|
    begin
      Class.new.send(m, bad, RecFeat)
    rescue TypeError => e
      p e.message
    end
  end
end

# the builtin feature methods are private, and an undef of an override
# hides them
module PrivFeat; end
[:append_features, :prepend_features, :extend_object].each do |m|
  begin
    PrivFeat.public_send(m, Class.new)
  rescue NoMethodError => e
    p e.message
  end
end
module UndefFeat
  def self.append_features(base) = nil
end
UndefFeat.singleton_class.send(:undef_method, :append_features)
uc = Class.new
[-> { UndefFeat.send(:append_features, uc) }, -> { uc.include(UndefFeat) }].each do |l|
  begin
    l.call
  rescue NoMethodError => e
    p e.message
  end
end
p uc.ancestors.include?(UndefFeat)
