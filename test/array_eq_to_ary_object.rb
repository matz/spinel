# Array#== asks an operand with a public to_ary: the answer is `object == array`.
class A
  def to_ary = [1]
  def ==(o)
    puts "eq #{o.inspect}"
    5
  end
end
class B < A; end
class C
  include Comparable
  def to_ary = [1]
  def <=>(o) = 0
end
class Plain
  def to_ary = [1]
end
class Hidden
  def to_ary = [1]
  private :to_ary
  def ==(o) = true
end
class Kept
  def to_ary = [1]
  protected :to_ary
  def ==(o) = true
end
class Two
  def to_ary = [1]
  def ==(o, x) = true
end
class Boom
  def to_ary = [1]
  def ==(o) = raise("boom")
end
class L < Array; end
def l = (puts "l"; [1])
def r = (puts "r"; Boom.new)

a = A.new
p [1] == a
p ["x"] == a
p [] == a
p [1, "a"] == a
p [1] != a
p [1] === a
p [1] == B.new
p [1] == C.new
p [1] == Plain.new
p [1] != Plain.new
p [1] == Hidden.new
p [1] != Hidden.new
p [1] == Kept.new
s = L.new
s << 1
p s == a
case [1]
when a then puts "when"
end
begin
  p [1] == Two.new
rescue ArgumentError => e
  puts e.message
end
begin
  p l == r
rescue => e
  puts e.message
end
none = nil
none = [1] if ARGV.size > 5
p none == a
