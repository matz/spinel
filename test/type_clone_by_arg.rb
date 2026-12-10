# A small method whose parameter takes values of several classes, and whose
# body asks that parameter's class, is copied per settled argument type
# (make_type_clones): each call passing one type binds a copy whose class
# tests the type decides, so its value has the kept arms' type. Every
# answer is the one the method as written gives.
module R
  def self.num(n = nil)
    case n
    when Integer then n * 2
    when Float then n * 0.5
    when nil then 0.25
    else raise ArgumentError, "bad #{n}"
    end
  end

  def self.kind(v)
    if v.is_a?(String) then "s:#{v.size}"
    elsif v.is_a?(Symbol) then "y:#{v}"
    else "o:#{v.inspect}"
    end
  end

  # a later optional the call leaves out takes this method's default
  def self.go(a, b = 1)
    case a
    when Integer then [a, b]
    else [a.to_s, b]
    end
  end
end

x = R.num(10)
y = R.num(3.0)
z = R.num
p x + 1, y, z
p R.num(2**40)
p R.num(nil)

# a value that may be nil at run time keeps the general method
s = ARGV.empty? ? nil : 5
p R.num(s)

# a call whose argument's class is known only at run time
[4, 1.5, nil].each { |v| p R.num(v) }
begin
  R.num("x")
rescue ArgumentError => e
  puts e.message
end

p R.kind("abc"), R.kind(:sym), R.kind(7)
p R.go(5), R.go(5, 2), R.go("q")

# a subclass's own class method is reached through its own receiver
class Base
  def self.of(v)
    case v
    when Integer then int(v)
    else "other"
    end
  end
  def self.int(v) = "Base.int #{v}"
end
class Sub < Base
  def self.int(v) = "Sub.int #{v}"
end
p Base.of(1), Sub.of(1), Sub.of("z")

# a class whose === the program defines answers as it says
class Picky
  def self.===(other) = other == 42
end
def picky(v)
  case v
  when Picky then "matched"
  else "not"
  end
end
p picky(42), picky(41), picky("s")

# random_number's shape: an Integer bound, a Float bound, none, and an
# Integer or a Float Range, each its own copy (a Range's ends are locals
# of the copy, decided there too)
module SR
  def self.number(n = nil)
    case n
    when Integer then SR.below(n)
    when Float then n > 0.0 ? 0.375 * n : 0.375
    when Range
      first = n.begin
      last = n.end
      if first.is_a?(Integer)
        span = last - first
        span += 1 unless n.exclude_end?
        span <= 0 ? 0.375 : first + SR.below(span)
      else
        lo = first.to_f
        hi = last.to_f
        lo + 0.375 * (hi - lo)
      end
    when nil then 0.375
    else raise ArgumentError, "invalid argument - #{n}"
    end
  end
  def self.below(n) = (n * 7919 + 13) % n
end
p SR.number(10), SR.number, SR.number(2.5), SR.number(5..7), SR.number(0.5..0.75), SR.number(3...3)

# a method that hands its parameter on to the split one is split too
module SR
  def self.rand(n = nil) = number(n)
end
p SR.rand(3), SR.rand(1.5), SR.rand
