# A send whose name a method answers: each arm of the receiver's class is
# built, and these four did not compile.
def nm(d) = (ARGV[0] || d).to_sym

class Object
  private attr_writer :pw
  def pwv = @pw
end

# an Array subclass's bsearch, its block's parameter shared with the other arms
class L < Array; end
a = L.new([1, 2, 3])
p a.send(nm("sum")) { |e| a[e - 1] }
p a.send(nm("bsearch")) { |e| e >= 2 }

# inject's answer from a block that may answer nil
p %w[a bb ccc].__send__(nm("each")) { |d| d.size if d.size > 1 }
p((%w[a bb ccc].__send__(nm("inject")) { |s, d| d.size if d.size > 1 }))

# an Integer's & | ^ div modulo given a Range
r = 0..2
p(13.public_send(nm("[]"), r))
p((13 & r rescue [$!.class, $!.message]))
p((13 ^ (0..2) rescue [$!.class, $!.message]))
p((13.public_send(nm("|"), r) rescue [$!.class, $!.message]))
p((13.public_send(nm("div"), r) rescue [$!.class, $!.message]))
p((13.modulo(r) rescue [$!.class, $!.message]))
p((13 << r rescue [$!.class, $!.message]))

# an Integer's ceildiv, fdiv and remainder given a divisor held boxed
[2.5, Rational(3, 2), 4, -4, "s", nil, 0..1].each do |x|
  p [x, (13.send(nm("ceildiv"), x) rescue [$!.class, $!.message]), (13.send(nm("fdiv"), x) rescue [$!.class, $!.message])]
end
[4, -4, 0, :a, [1]].each { |x| p((13.send(nm("remainder"), x) rescue [$!.class, $!.message])) }

# the reopened Object's private attr_writer on an Object
o = Object.new
o.__send__(nm("pw="), 7)
p o.pwv
