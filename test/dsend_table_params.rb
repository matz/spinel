# Parameters of every kind behind a send by a computed name, and the
# ArgumentError a wrong count raises. (A send of one argument at most: one
# of more, or with a block, may be a define_method of a name the load
# record cannot read.)
class Calc
  def opt(a, b = 10) = "opt #{a} #{b}"
  def rest(a, *r) = "rest #{a} #{r.inspect}"
  def kw(a, k: 1, j: 2) = "kw #{a} #{k} #{j}"
  def reqkw(a, k:) = "reqkw #{a} #{k}"
  def none = "none"
  def post(a, *m, z) = "post #{a} #{m.inspect} #{z}"
  def two(a, b) = "two #{a} #{b}"
  def defaults(a = 1, b = a + 1) = "defaults #{a} #{b}"
end

class Other
  def opt(a, b = 20) = "other opt #{a} #{b}"
  def none = "other none"
end

# (every count is one some definition of each name takes)
class Any
  def opt(*a) = "any opt #{a.size}"
  def none(*a) = "any none #{a.size}"
  def rest(*a) = "any rest #{a.size}"
  def kw(*a) = "any kw #{a.size}"
  def reqkw(*a) = "any reqkw #{a.size}"
  def post(*a) = "any post #{a.size}"
  def two(*a) = "any two #{a.size}"
  def defaults(*a) = "any defaults #{a.size}"
end

def call0(o, n)
  o.send(n)
rescue ArgumentError => e
  "ArgumentError: #{e.message}"
end

def call1(o, n, x)
  o.send(n, x)
rescue ArgumentError => e
  "ArgumentError: #{e.message}"
end

objs = [Calc.new, Other.new, Any.new]
puts call0(objs[2], "two".dup), call1(objs[2], "two".dup, 3)
objs.each do |o|
  puts call1(o, "o" + "pt", 1)
  puts call0(o, "o" + "pt")
  puts call0(o, "no" + "ne")
  puts call1(o, "no" + "ne", 1)
end
c = objs[0]
puts call1(c, "re" + "st", 1)
puts call0(c, "re" + "st")
puts call1(c, "k" + "w", 1)
puts call1(c, "req" + "kw", 1)
puts call1(c, "po" + "st", 1)
puts call0(c, "po" + "st")
puts call1(c, "tw" + "o", 1)
puts call0(c, "defa" + "ults")
puts call1(c, "defa" + "ults", 5)
