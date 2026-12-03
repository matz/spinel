# A send by a computed name with a count no definition of the name takes
# raises the ArgumentError of the receiver's method, in CRuby's words: the
# send has no case of the name for that count, and used to raise
# NoMethodError. A receiver with no method of the name still raises
# NoMethodError, and a class method's count is the class's.
class Pt
  attr_accessor :x
  def initialize = @x = 1
  def two(a, b) = a + b
  def kw(a, k:) = a + k
  def self.make(a) = a
end

class Other
  def two(a, b, c) = a + b + c
end

def try
  yield
rescue ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end

objs = [Pt.new, Other.new, 5]
objs.each do |o|
  n = "tw" + "o"
  puts try { o.send(n, 1) }
end
pt = Pt.new
puts try { pt.send("x".dup, 1) }
puts try { pt.send("x=".dup) }
puts try { pt.send("k" + "w") }
puts try { Pt.send("ma" + "ke") }
puts try { pt.public_send("tw" + "o", 1) }
