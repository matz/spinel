# main has a few methods of its own, and an object or a class can: an undef in Object does not reach them
module Added; def added = :added; end
def self.format(*) = :own
o = Object.new
def o.inspect = "O"
def o.dup = :dup
def o.go = [inspect, dup]
def o.gone = hash
class Holder
  def self.name = :named
  def self.freeze = :froze
  def self.go = [name, freeze]
  p name, freeze
end
class Object
  undef_method :to_s, :inspect, :format, :dup, :hash, :freeze, :puts
  %i[include using public private define_method].each { |n| undef_method(n) rescue nil }
end
class Module
  undef_method :name
end
p to_s, inspect.class, format("%d", 1)
include Added
p added
public
def pub = 1
private
def priv = 2
define_method(:made) { 3 }
p Object.new.pub, made, (Object.new.priv rescue $!.class)
p o.go, (o.gone rescue $!.name)
p Holder.go
class Holder; p name, freeze; end
p((puts("x") rescue $!.name), (dup rescue $!.class), (hash rescue $!.class))
