# reading a class variable that was never set raises NameError; one that the
# class body sets, or a write has set, reads its value
module M
  def self.a = @@a
  def self.a=(v)
    @@a = v
  end
end
begin
  p M.a
rescue NameError => e
  p e.class, e.message, e.name
end
p defined?(M.a)
M.a = 1
p M.a

class Box
  @@made = 0
  @@x, @@y = 1, "two"
  def made = @@made
  def pair = [@@x, @@y]
  def list = @@list
  def add(v) = @@list << v
  def start = (@@list = [])
  def later = (@@s, @@t = "s", 2)
  def s = @@s
  def t = @@t
end
p Box.new.made
p Box.new.pair
begin
  Box.new.add(1)
rescue NameError => e
  p e.message
end
Box.new.start
p Box.new.add(1)
p Box.new.list
begin
  p Box.new.s
rescue NameError => e
  p e.message
end
Box.new.later
p Box.new.s, Box.new.t

class Cond
  if ARGV.size > 9
    @@c = :never
  end
  def self.c = @@c
  def self.set = class_variable_set(:@@c, :set)
end
begin
  p Cond.c
rescue NameError => e
  p e.message
end
Cond.set
p Cond.c

module Cfg
  @@level = 3
  def level = @@level
end
class Use
  include Cfg
end
p Use.new.level
