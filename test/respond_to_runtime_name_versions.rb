# respond_to? of a name only the run knows, on an instance, answers as of where it runs: a def or an attr a later
# reopening adds is not there yet, and one a method body asks before and after the reopening sees both; a reopened
# builtin's word that makes a builtin method private hides it from respond_to? without include_all.
class Sample
end
s = Sample.new
name = :value
name = nil if ARGV.size > 99
p s.respond_to?(name)
class Sample
  attr_reader :value
end
p s.respond_to?(name)

class Plain
end
d = :value
d = :x if ARGV.size > 99
p Plain.new.respond_to?(d)
class Plain
  def value = 1
end
p Plain.new.respond_to?(d)

class Later
end
def asks(n) = Later.new.respond_to?(n)
p asks(:value)
class Later
  def value = 1
end
p asks(:value)

class Loop
end
l = :value
l = :x if ARGV.size > 99
[1, 2].each { p Loop.new.respond_to?(l) }
class Loop
  def value = 1
end
p Loop.new.respond_to?(l)

class Base
  def go = 1
end
class Kid < Base
end
def ask(o, n) = o.respond_to?(n)
p ask(Kid.new, :go), ask(Base.new, :hi)
class Base
  def hi = 2
end
p ask(Kid.new, :hi), ask(1, :hi), ask(nil, :go)

class Integer
  private :succ
  protected :abs
  private :to_s
end
n = :succ
n = :x if ARGV.size > 99
m = :abs
m = :x if ARGV.size > 99
t = :to_s
t = :x if ARGV.size > 99
p 5.respond_to?(n), 5.respond_to?(n, true), 5.respond_to?(m), 5.respond_to?(m, true)
p 5.respond_to?(t), 5.respond_to?(t, true), "x".respond_to?(t)
