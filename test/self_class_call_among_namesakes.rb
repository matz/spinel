# `self.class.m` among unrelated classes with a class method of the name:
# the arguments and the value are those of the receiver's own classes.
class A
  def self.reg(x) = x
  def reg(x) = self.class.reg(x)
end
class B
  def self.reg(x) = x
  def reg(x) = self.class.reg(x)
end
p A.new.reg(1), B.new.reg("s")

class Base
  def self.reg(x) = [name, x]
end
class Mid < Base
  def reg(x) = self.class.reg(x)
end
class Low < Mid
  def self.reg(x) = [:low, x]
end
p Mid.new.reg(2.5), Low.new.reg(:y)

class Top
  def take(x) = self.class.take(x)
  def flag = self.class.flag
end
class Kid < Top
  def self.take(x) = x
  def self.flag = nil
end
class Kid2 < Top
  def self.take(x) = [x]
  def self.flag = 7
end
p Kid.new.take(3), Kid2.new.take("t"), Kid.new.flag, Kid2.new.flag

module Says
  def say = self.class.word
end
class W
  include Says
  def self.word = "w"
end
class V
  include Says
  def self.word = 9
end
p W.new.say, V.new.say
