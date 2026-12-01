# A boxed call's arm reads an argument a later one writes from the temp the
# dispatch took it into, in Ruby's order: the String arm, a class arm and
# the program's root method alike, for a local, an ivar and a global.
class Object
  def center(a, b) = [:root, a, b]
  def write(*a) = [:root, *a]
end
class Foo; def center(a, b) = [:foo, a, b]; end
def bump = $k = 9

[Foo.new, nil, "x"].each do |v|
  k = 5
  p v.center(k, (k = 7; "*"))
  @k = 5
  p v.center(@k, (@k = 7; "*"))
  $k = 5
  p v.center($k, (bump; "*"))
  k = 5
  p v.center(k, (k += 1; "*"))
  k = 5
  p [v.center(k, (k = 7; "*")), v.center(k, (k = 8; "*"))]
end

def tail(v, k) = v.center(k, (k = 7; "*"))
[Foo.new, nil, "x"].each { |v| p tail(v, 5) }

[$stdout, nil].each do |v|
  k = 5
  p v.write(k, (k = 7; "*\n"))
end

# CodeRabbit's shape: the later operand is itself the call's argument
o = [nil, Object.new][0]; n = 4
p o.center(n, n = 9)
