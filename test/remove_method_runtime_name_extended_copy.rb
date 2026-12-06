# A module method that removes a method named by a value, extended into a
# class and called on it, removes the class's own method: its calls reach
# the superclass's (one with no value too), and one with nothing behind it
# raises NoMethodError, however it is called. A subclass that has no method
# of the name cannot remove it.
module Dropper
  def drop_if_own(method)
    remove_method(method) if method_defined?(method, false)
  end
end
class Base
  def greet(who) = "hello #{who}"
  def log(msg)
    puts "base: #{msg}"
  end
end
class Conf < Base
  extend Dropper
  def greet(who) = "hi #{who}"
  def log(msg)
    puts "conf: #{msg}"
  end
  def gone = 1
  drop_if_own :never
end
class Sub < Conf
  def self.rm(n) = remove_method(n)
end
def attempt
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
c = Conf.new
s = Sub.new
b = Base.new
attempt { [c.greet("a"), s.greet("b"), b.greet("c")] }
c.log("x")
b.log("y")
list = [:greet, :log, :gone]
Conf.drop_if_own(list[0])
attempt { [c.greet("a"), s.greet("b")] }
Conf.drop_if_own(list[1])
c.log("x")
s.log("z")
gn = list[2]
Conf.drop_if_own(gn)
attempt { c.gone }
attempt { [c.respond_to?(:gone), c.respond_to?(gn), Conf.method_defined?(:gone)] }
attempt { c.send(gn) }
attempt { [c].map(&:gone) }
attempt { Sub.rm(list[0]) }
