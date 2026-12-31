# spinel: share
# spinel: gc-stress
# `when x` boxes both sides for the compare, and some boxes are a new copy: of a
# value object, a Rational, a Complex, a Range, a Process::Tms, or a String such
# as $1. Making one box could collect the other side, which nothing held, so
# under SPINEL_GC_STRESS=2 these arms did not match, or the program crashed.

class Point # no writer: held by value, copied into its box
  include Comparable
  attr_reader :first
  def initialize(first) = @first = first
  def <=>(other) = first <=> other.first
end

class Cell # a writer: held by pointer
  include Comparable
  attr_accessor :first
  def initialize(first) = @first = first
  def <=>(other) = first <=> other.first
end

def item(i) = i == 0 ? Cell.new(1.0) : (1..3)
def number(i) = i == 0 ? Rational(5, 2) : Complex(5, 2)
def word(i) = i == 0 ? "b" + "c" * 1 : 5
def failure(i) = RuntimeError.new("b" + "oom" * i)
def size_of(n) = ("x" * n).size

pt = Point.new(1.0)
q = Rational(5, 2)
z = Complex(5, 2)

case Point.new(1.0)
when pt then puts "value object, value object"
else puts "no match"
end

case Point.new(1.0)
when Cell.new(1.0) then puts "value object, new object"
else puts "no match"
end

case 1..3
when Cell.new(1.0) then puts "Range, new object"
else puts "no match"
end

case Cell.new(1.0)
when pt then puts "new object, value object"
else puts "no match"
end

# (lost only where the C compiler evaluates arguments right to left)
case Rational(3, 1)
when size_of(3) then puts "Rational, Integer of an allocating call"
else puts "no match"
end

# a subject that is a box already
case item(0)
when pt then puts "boxed object, value object"
else puts "no match"
end

case number(0)
when z then puts "wrong"
when q then puts "boxed Rational, Rational"
else puts "no match"
end

puts(case number(1)
     when q then "wrong"
     when z then "boxed Complex, Complex"
     else "no match"
     end)

# more boxes that are a new copy, a case for each: one such `when` is enough to
# keep the subject for the whole case
case word(0)
when "a".."e" then puts "boxed String, String Range"
else puts "no match"
end

letters = "a".."e"
puts(case word(0)
     when letters then "boxed String, held String Range"
     else "no match"
     end)

"xbcx" =~ /(bc)/
case word(0)
when $1 then puts "boxed String, capture"
else puts "no match"
end

case word(0)
when $0 then puts "wrong"
when "bc" then puts "boxed String, program name"
else puts "no match"
end

times = Process.times
puts(case word(0)
     when times then "wrong"
     when "bc" then "boxed String, Process::Tms"
     else "no match"
     end)

# an exception subject meets a boxed Rational, then the arm that reads it
case failure(1)
when q then puts "wrong"
when RuntimeError then puts "new exception, Rational"
else puts "no match"
end
