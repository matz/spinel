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
