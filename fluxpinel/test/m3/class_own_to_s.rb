# A to_s and an inspect that the program gives to a class or a module, in
# each place that prints the class
def show(k)
  puts "#{k}", [k].join("-"), [[k], "z"].join("-"), k, String(k), "%s %p" % [k, k]
  p k, [k], { k => 1 }, Struct.new(:q).new(k)
  print k, "\n"
  $stdout.write(k, "\n")
  $stdout << k << "\n"
  puts [k, 1].inspect, [k].to_s, k.to_s, k.inspect, :"#{k}".inspect
end

class Def
  def self.to_s = "to_s of Def"
  def self.inspect = "inspect of Def"
end
module Mod
  def self.to_s = "to_s of Mod"
end
class Sub < Def; end
aliased = Class.new do
  @name = "a name"
  class << self
    def name = @name
    alias to_s name
    alias inspect name
  end
end
module Texts
  def inspect = "inspect of Texts, #{name}"
end
class Ext
  extend Texts
end
[Def, Mod, Sub, aliased, Ext, String].each { |k| show(k) }

# a to_s that returns no String
class Odd
  def self.to_s = 5
  def self.inspect = :sym
end
p Odd
puts "#{Odd}".sub(/0x\h+/, "0x")

# a method of Object comes after the one of Module
class Object
  def to_s = "to_s of Object"
end
class Plain; end
puts "#{Plain} #{Def} #{Plain.new}", [Plain].join

class Module
  def to_s = "to_s of Module"
end
puts "#{Plain} #{Def}"
