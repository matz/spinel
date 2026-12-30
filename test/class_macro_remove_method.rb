# A class macro that takes a method away by a name it is given.
class Config
  def self.setting(name, value)
    remove_method(name) if method_defined?(name)
    define_method(name) { value }
  end

  def port = 1
  setting :port, 80
  setting :host, "h"
  p new.host
  setting :host, "h2"
end
c = Config.new
p c.port, c.host, Config.instance_methods(false).sort

# only the class's own methods asked for
class Base
  def lim = 0
  def self.own(name)
    remove_method(name) if method_defined?(name, false)
    define_method(name) { "own #{name}" }
  end
end

class Kid < Base
  def cap = 1
  own :lim
  own :cap
end
p Base.new.lim, Kid.new.lim, Kid.new.cap

# an accessor, and a copy kept under another name
class Gauge
  attr_accessor :level
  alias_method :plain_level, :level
  def self.shown(name)
    remove_method(name) if method_defined?(name)
    define_method(name) { "<#{@level.inspect}>" }
  end
  shown :level
end
g = Gauge.new
g.level = 4
p g.level, g.plain_level

# a method_removed hook runs, and a super in the new method reaches the superclass's
class Top
  def hi = "top"
end

class Sub < Top
  def self.method_removed(name) = puts("removed #{name}")
  def self.loud(name)
    remove_method(name) if method_defined?(name, false)
    define_method(name) { super().upcase }
  end
  def hi = "sub"
  p new.hi
  loud :hi
end
p Sub.new.hi
