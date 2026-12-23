# A define_method block that takes keywords and reads a local of an
# enclosing block (an iterator's block parameter) keeps that local, and
# binds its keywords, defaults, **rest and keyword errors as CRuby does,
# at the top level and in a class body.

[10].each do |v|
  define_method(:m1) { |a:, b: 2| a + b + v }
end
p m1(a: 1)
p m1(a: 1, b: 5)

[ARGV.size + 3, ARGV.size + 4].each do |v|
  if v == 3
    define_method(:three) { |x, k: v, **rest| [x, k, v, rest] }
  else
    define_method(:four) { |*xs, k: 0| [xs, k, v] }
  end
end
p three(1)
p three(1, k: 9, z: 8)
p four
p four(1, 2, k: 5)

class Box
  [10, ARGV.size + 20].each do |v|
    if v == 10
      define_method(:ten) { |a:, b: 2| a + b + v }
    else
      define_method(:twenty) { |a:, b: (a * 2), **o| [a + b + v, o] }
    end
  end
  ["s"].each do |pre|
    define_method(:tag) { |name, *more, sep: "-"| [pre, name, *more].join(sep) }
  end
end
box = Box.new
p box.ten(a: 1)
p box.twenty(a: 1)
p box.twenty(a: 1, b: 3, z: 9)
p box.tag("x")
p box.tag("x", "y", sep: "+")

begin
  m1
rescue ArgumentError => e
  puts e.message
end
begin
  m1(b: 1)
rescue ArgumentError => e
  puts e.message
end
begin
  m1(a: 1, c: 2)
rescue ArgumentError => e
  puts e.message
end
begin
  box.ten(a: 1, c: 2, d: 3)
rescue ArgumentError => e
  puts e.message
end
begin
  box.twenty
rescue ArgumentError => e
  puts e.message
end

# the keywords as written, for reflection
p method(:m1).arity, method(:three).arity
p method(:m1).parameters
p Box.instance_method(:twenty).parameters

# a singleton method's closure binds them too
class Box
  [7].each { |v| define_singleton_method(:sm) { |a:, b: 1| a + b + v } }
end
[5].each { |v| Box.define_singleton_method(:sn) { |a, k: v| a + k } }
p Box.sm(a: 1), Box.sn(1), Box.sn(1, k: 2)
