# A visibility word in an extended module applies only where it ran.
never = ARGV.size > 0
ran = ARGV.size == 0

module Skipped
  def a = 1
  private :a if ARGV.size > 0
end
module Ran
  def b = 2
  private :b if ARGV.size == 0
end
module Base
  def c = 10
end
module Sub
  include Base
  def c = super + 1
  private :c if ARGV.size > 0
end

class Host; end

def refused
  p yield
rescue NoMethodError => e
  puts e.message[/\A\w+ method '\w+'/]
end

o = Host.new
o.extend(Skipped)
refused { o.a }
p o.respond_to?(:a)
p o.public_send(:a)

q = Host.new
q.extend(Ran)
refused { q.b }
p q.respond_to?(:b)
p q.send(:b)

r = Host.new
r.extend(Sub)
refused { r.c }

s = Host.new
class << s
  include Skipped
end
refused { s.a }
p s.respond_to?(:a)


# A def on another object's singleton is still the one that answers.
module Named
  def who = 1
  private :who if ARGV.size > 0
end
class Parent
  def who = 11
end
class Child < Parent; end
class Plain; end

u = Child.new
def u.who = 22
v = Child.new
class << v
  def who = 33
end
w = Plain.new
w.extend(Named)
p u.who
p v.who
p Child.new.who
p w.who

# A def on the extended object itself answers, over its class's and with super.
module Extra
  def extra = 1
  private :extra if ARGV.size > 0
end
class Owner
  def x = 11
  private :x if ARGV.size > 0
end
own = Owner.new
own.extend(Extra)
def own.x = 22
p own.x
