# A def in a Proc a local holds, run by K.class_eval(&b) or K.module_eval(&b)
# as a statement, is K's instance method.

class Thing; end
module Greeting; end

hello = proc { def hello = "hello" }
Thing.class_eval(&hello)
p Thing.new.hello

wave = Proc.new do
  def wave = :wave
  def bow(n) = "bow" * n
end
Greeting.module_eval(&wave)
class Guest
  include Greeting
end
p Guest.new.wave
p Guest.new.bow(2)

def install(flag)
  later = proc { def later = :later }
  if flag
    Thing.class_eval(&later)
  end
end
p Thing.method_defined?(:later)
install(true)
p Thing.new.later
p Thing.method_defined?(:later)

class Other
  from_other = proc { def from_other = :from_other }
  Thing.class_eval(&from_other)
end
p Thing.new.from_other
p Other.method_defined?(:from_other)

top = proc { def top_level = :top_level }
Thing.class_exec(&top)
top.call
p Thing.new.top_level
p top_level
