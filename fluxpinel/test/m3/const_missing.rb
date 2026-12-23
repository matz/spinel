# const_missing of a class or a module, own, extended, prepended and through super
module Acc
  def self.included(base)
    ext = Module.new { def const_missing(n) = n == :OLD ? [:old, self] : super }
    base.singleton_class.prepend ext
  end
end
class Time; include Acc; end
p Time::OLD, (Time::NOPE rescue $!.message)
module Enumerable
  def self.const_missing(n) = n == :Sole ? 1 : super
end
p Enumerable::Sole, (Enumerable::Z rescue $!.message), Time.const_get(:OLD)
m = Module.new { include Acc }
p m::OLD.first
class Object2; class << self; def const_missing(n) = [:cm, n]; end; end
p Object2::Q
class Array; extend(Module.new { def const_missing(n) = [:ext, n] }); end
p Array::Q
class Array; p Q rescue p $!.message; end
class Base; def self.const_missing(n) = "base #{n}"; end
class Kid < Base; def m = Zork; end
p Kid.new.m, Kid::Abc, Base.const_get("Abc"), (defined?(Kid::Abc)), Kid.const_defined?(:Abc)
Kid::Abc ||= 3
p Kid::Abc
p (String.const_missing(:Abc) rescue [$!.class, $!.message, $!.name])
