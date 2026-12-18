# A value pattern asks the value's ===, which for an Integer against an
# object it does not know is the object's ==. A subject the compiler holds
# as a program object, by value or by pointer, is no C integer to compare.
class Num
  def initialize(v) = @v = v
  def ==(o) = (puts "Num== #{o.inspect}"; @v == o)
  def inspect = "Num(#{@v})"
end

class Ref
  attr_accessor :v
  def initialize(v) = @v = v
  def ==(o) = (puts "Ref== #{o.inspect}"; @v == o)
  def inspect = "Ref(#{@v})"
end

[Num.new(1), Num.new(2), Num.new(5)].each do |x|
  case x
  in 1 then puts "one"
  in 2 | 3 then puts "two or three"
  else puts "none"
  end
end

# (shared and written through another reference: held by pointer)
r = Ref.new(0)
refs = [r, Ref.new(5)]
refs[0].v = 2
case r
in 1 then puts "r1"
in 2 then puts "r2"
end

p((Num.new(1) in 1))
p((Ref.new(4) in 1 | 2))

# A pinned object against an Integer subject asks the object's == too.
n = Num.new(7)
case 7
in ^n then puts "pinned hit"
else puts "pinned miss"
end

# A Comparable's == comes from its <=>; a Range subclass pinned covers.
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = (o.is_a?(Ver) ? n <=> o.n : n <=> o)
end
case Ver.new(3)
in 3 then puts "ver 3"
else puts "ver none"
end

class Span < Range; end
span = Span.new(1, 5)
case 3
in ^span then puts "span covers"
else puts "span misses"
end

# Object#=== is the very object before its ==: a pin holding the subject
# itself matches, though its == says false.
class Never
  def ==(o) = (puts "Never=="; false)
end
nv = Never.new
held = ARGV.size > 9 ? 1 : nv
case nv
in ^held then puts "same object"
else puts "other object"
end
arr = [Never.new]
same = ARGV.size > 9 ? 1 : arr
case arr
in ^same then puts "same array"
else puts "other array"
end

begin
  Num.new(8) => 9
rescue NoMatchingPatternError => e
  puts "#{e.class}: #{e.message}"
end
