# The kinds of class and module that clone and dup leave out: each raises
# NoMethodError, as before, and no partial copy is made. CRuby copies them.
require "strscan"
module Ref; refine(String) { def rr = 1 }; end
module SP; end
class SM; class << self; prepend SP; end; end
class MyMod < Module; end
S = Struct.new(:a); S2 = Class.new(S); D = Data.define(:a)
class SA < Array; end; class SS < String; end; class SH < Hash; end; class E < StandardError; end
class Sc < StringScanner; end
[S, S2, D, SA, SS, SH, E, Sc, SM, Ref, String, Array, Integer, Kernel, Comparable, StringScanner, Object, BasicObject, Module, Class].each do |k|
  [:clone, :dup].each do |m|
    begin
      k.__send__(m)
      puts "#{k} #{m}: COPIED"
    rescue NoMethodError
      next
    rescue => e
      puts "#{k} #{m}: #{e.class} #{e.message}"
    end
  end
end
# a method_added that reaches a class or a module with methods, which CRuby
# calls on the copy
class Hooked
  def self.method_added(n) = super
  def x = 1
end
class HookedSub < Hooked
  def y = 2
end
module HookedMod
  def self.method_added(n) = super
  def x = 1
end
class Listed
  @list = []
  def self.method_added(n) = (@list += [n])
  def x = 1
end
class SingleHooked; def self.method_added(n) = super; end
class SingleSub < SingleHooked; def self.s = 5; end
[Hooked, HookedSub, HookedMod, Listed, SingleHooked, SingleSub].each do |k|
  [:clone, :dup].each do |m|
    begin
      k.__send__(m)
      puts "#{k} #{m}: COPIED"
    rescue NoMethodError
      next
    rescue => e
      puts "#{k} #{m}: #{e.class} #{e.message}"
    end
  end
end

class Module; def method_added(n) = super; end
class Any; def x = 1; end
begin; Any.clone; puts "Any COPIED"; rescue NoMethodError; end
puts "done"
