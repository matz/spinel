# A send by a computed name with several arguments, a splat, keywords
# (literal and `**`) and a block, forwarded and literal: the arguments
# reach the method the name selects as a direct call passes them, and a
# wrong count raises CRuby's ArgumentError.
class Calc
  def opt(a, b = 10) = "opt #{a} #{b}"
  def rest(a, *r) = "rest #{a} #{r.inspect}"
  def kw(a, k: 1, j: 2) = "kw #{a} #{k} #{j}"
  def reqkw(a, k:) = "reqkw #{a} #{k}"
  def blk(a, &b) = "blk #{b.call(a)}"
  def yl(a) = "yl #{yield(a)}"
  def none = "none"
  def post(a, *m, z) = "post #{a} #{m.inspect} #{z}"
  def kwrest(a, **o) = "kwrest #{a} #{o.inspect}"
end

class Other
  def opt(a, b = 20) = "other opt #{a} #{b}"
  def none = "other none"
end

def call(o, n, *args, **kw, &b)
  o.send(n, *args, **kw, &b)
rescue ArgumentError => e
  "ArgumentError: #{e.message}"
end

objs = [Calc.new, Other.new]
objs.each do |o|
  puts call(o, "o" + "pt", 1)
  puts call(o, "o" + "pt", 1, 2)
  puts call(o, "o" + "pt")
  puts call(o, "no" + "ne")
  puts call(o, "no" + "ne", 1)
end
c = objs[0]
puts call(c, "re" + "st", 1)
puts call(c, "re" + "st", 1, 2, 3)
puts call(c, "re" + "st")
puts call(c, "k" + "w", 1)
puts call(c, "k" + "w", 1, k: 5)
puts call(c, "k" + "w", 1, j: 7, k: 8)
puts call(c, "req" + "kw", 1, k: 3)
puts call(c, "req" + "kw", 1)
puts call(c, "b" + "lk", 4) { |x| x * 3 }
puts call(c, "y" + "l", 5) { |x| x + 1 }
puts call(c, "po" + "st", 1, 2)
puts call(c, "po" + "st", 1, 2, 3, 4)
puts call(c, "po" + "st", 1)
puts call(c, "kw" + "rest", 1, x: 2, y: 3)
total = 0
c.send("b" + "lk", 2) { |x| total += x; x }
puts total
puts c.send("o" + "pt", 3, 4)
puts c.send("k" + "w", 3, k: 9)
args = [6, 7]
puts c.send("o" + "pt", *args)
opts = { k: 4, j: 5 }
puts c.send("k" + "w", 0, **opts)
pr = proc { |x| x * 10 }
puts c.send("b" + "lk", 3, &pr)
