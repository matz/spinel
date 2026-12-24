# An alias in an iterator's block or in the right operand of && or || is made
# where it runs, as one in a branch is: a copy of the def above it, taken as
# the def stands when the alias runs.
def a = 1
[1].each { alias c a }
on = [1].first == 1
on && (alias b a; 1)
off = !on
off || (alias d a; 2)
off && (alias never a; 3)
[].each { alias none a }
def a = 9
p c, b, d
begin
  never
rescue NameError => e
  puts e.class
end
begin
  none()
rescue NameError => e
  puts e.class
end

class K
  def m = :m
  [1, 2].each { |i| alias n m }
  flag = [1].first == 1
  flag && (alias o m; nil)
  def m = :changed
end
p K.new.n, K.new.o, K.new.m
p K.instance_methods(false).sort

# ...and one in a branch of the def or define_method it names, ahead of it
# there: the definition has run wherever the alias does.
$on = [1].first == 1
class L
  if $on
    def p1 = :p1
    alias p2 p1
    define_method(:q1) { :q1 }
    [1].each { alias q2 q1 }
  end
end
p L.new.p2, L.new.q2

# ...and one of a method the class inherits from a top-level superclass's
# plain def: a copy of that def.
class P
  def m = 7
end
class KP < P
  [1].each { alias n m }
end
p KP.new.n
