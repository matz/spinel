# constants whose names begin with (or hold) a non-ASCII capital
Ü = 7
p Ü
XÜ = [7, ARGV.size]
p XÜ
p defined?(Ü)
p Object.const_get(:Ü)

module Inner
  Ü = 7
  p Ü
end
p Inner::Ü
p Inner.const_get(:Ü)
p Inner.const_defined?(:Ü)
p defined?(Inner::Ü)

Ä, Ë = 1, 2
p [Ä, Ë]
Ï ||= 5
p Ï
Inner::Ö = :o
p Inner::Ö

class Ärger
  Ö = 3
  def self.m = Ö
end
p Ärger.m
p Ärger::Ö
p Ärger.name
p Ärger.const_get(:Ö)
p Ärger.constants
module Ünit
  def self.x = :x
end
p Ünit.x
p Ünit

Pünkt = Struct.new(:x)
p Pünkt.new(1).x
p Pünkt.name
Klässe = Class.new { def hi = :hi }
p Klässe.new.hi
p Klässe.name

module Setter
end
Setter.const_set(:Ÿ, 9)
p Setter::Ÿ

module Names
  Ü = 7
  ZZ = 8
end
names = ["Ü", "ZZ", "Ÿÿ", "ü", "zz"]
names << "Ü" if ARGV.size > 99
names.each do |n|
  begin
    p Names.const_get(n)
  rescue NameError => e
    p e.message
  end
  begin
    p Names.const_defined?(n)
  rescue NameError => e
    p e.message
  end
end
begin
  p Names.const_get(:ü)
rescue NameError => e
  p e.message
end
begin
  p Names.const_get(:Ÿÿ)
rescue NameError => e
  p e.message
end
p Names.const_defined?(:Ÿÿ)
begin
  p Names.const_defined?(:ü)
rescue NameError => e
  p e.message
end
begin
  p Names::Ÿÿ
rescue NameError => e
  p e.message
end
p defined?(Nöpe)
