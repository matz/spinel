# An include under a condition, then the class's own def of a name the
# module has: a call ahead of the def answers the module's method where the
# include has run, and raises where it has not.
module Feature
  def look = :feature
  def add(a, b) = [:feature, a + b]
  def each_twice = [yield(1), yield(2)]
end

class Ran
  include Feature if ARGV.empty?
  def t = look
  def u = add(1, 2)
  def v = each_twice { |x| x * 10 }
end

class Skipped
  include Feature unless ARGV.empty?
  def t = look
end

class Parent
  def look = :parent
end
class Child < Parent
  include Feature if ARGV.size > 5
  def t = look
end

p Ran.new.t
p Ran.new.u
p Ran.new.v
begin
  Skipped.new.t
rescue NameError => e
  p e.class
end
p Child.new.t

class Ran
  def look = :own
  def add(a, b) = [:own, a * b]
  def each_twice = [:own, yield(3)]
end
class Skipped
  def look = :own
end
class Child
  def look = :own
end

p Ran.new.t
p Ran.new.u
p Ran.new.v
p Skipped.new.t
p Child.new.t
