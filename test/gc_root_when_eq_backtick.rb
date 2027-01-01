# spinel: share
# spinel: gc-stress
# Regression tests for GC root leaks across backtick commands, container `case`
# matchers, String `when` ranges with computed ends, written boxed/String
# comparisons against `$1` / `$0` / backticks / value objects / containers,
# and `case` subjects matched against user objects or classes whose `#===` /
# `#<=>` drops its parameter before allocating.

def word_poly(i) = i == 0 ? "b" + "c" * 1 : 5
def word_str(n) = "b" + "c" * n
def tail(i) = "x" * i
def ints(n) = Array.new(n) { |i| i }
def strs(n) = Array.new(n) { |i| "s#{i}" }

class ValPt
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(ValPt) ? v <=> o.v : nil
end

class Size
  attr_accessor :n
  def initialize(n) = @n = n
  def ===(a)
    a = a.dup
    a << nil
    a << "x"
    a.size == n + 2
  end
end

class SubSize < Size
end

class HSize
  attr_accessor :n
  def initialize(n) = @n = n
  def ===(h)
    k = h.keys.map(&:to_s).join("-")
    k.size == n
  end
end

class DropCmp
  include Comparable
  attr_accessor :v
  def initialize(v) = @v = v
  def <=>(o)
    w = o.v
    o = nil
    pad = []
    8.times { |i| pad << "p#{i}#{v}" }
    v <=> w
  end
end

class DropClassMiss
  def self.===(o)
    o = nil
    pad = []
    8.times { |i| pad << "m#{i}" }
    false
  end
end

class DropClassHit
  def self.===(o)
    v = o.v
    o = nil
    pad = []
    8.times { |i| pad << "h#{i}" }
    v == 2
  end
end

# (a) Backtick and interpolated backtick in `case` with typed subjects
z = 5
case word_str(1)
when `printf zz` then puts "wrong"
when "bc" then puts "str backtick"
else puts "no match"
end

puts(case word_str(1)
     when `printf #{z}` then "wrong"
     when "bc" then "str interp backtick"
     else "no match"
     end)

case Array.new(3) { |i| i + 1 }
when `printf zz` then puts "wrong"
when [1, 2, 3] then puts "int array backtick"
else puts "no match"
end

t0 = Time.at(1000)
t1 = Time.at(0)
case Time.at(1000)
when (`printf zz`; t1) then puts "wrong"
when t0 then puts "time backtick"
else puts "no match"
end

# (b) Container `case` with fresh and held matchers (and subclass)
strs(1)
case ints(3)
when Size.new(3) then puts "arr fresh matcher"
else puts "no match"
end

case strs(3)
when SubSize.new(3) then puts "str arr sub matcher"
else puts "no match"
end

m1 = Size.new(1)
m2 = Size.new(3)
puts(case ints(3)
     when m1 then "wrong"
     when m2 then "arr held drop matcher"
     else "no match"
     end)

case({ "ab" => 1 })
when HSize.new(2) then puts "hash fresh matcher"
else puts "no match"
end

puts(case({ "ab" => 1 })
     when HSize.new(1) then "wrong"
     when HSize.new(2) then "hash expr fresh matcher"
     else "no match"
     end)

# (c) String `when` range with computed ends (inclusive, exclusive, prelude, backtick)
s = "bb" + tail(1)
case s
when ("a" + tail(1))..("c" + tail(1)) then puts "range stmt"
else puts "no match"
end

puts(case s
     when ("c" + tail(1))..("d" + tail(1)) then "wrong"
     when ("ba" + tail(1))...("bc" + tail(2)) then "range expr"
     else "none"
     end)

case "bb" + tail(1)
when ("a" + tail(1))..(["c", tail(1)].join) then puts "range right pre"
else puts "no match"
end

case "bb" + tail(1)
when `printf ax`..`printf cx` then puts "range backtick"
else puts "no match"
end

# (d) Written ==, !=, ===, <=>, <, <=, >, >=, eql?, equal?
"xbcx" =~ /(bc)/
puts(word_poly(0) == $1)
puts(word_poly(0) != $1)
puts(word_poly(0) === $1)
puts((word_poly(0) <=> $1) == 0)
puts(word_poly(0) < $1)
puts(word_poly(0) <= $1)
puts(word_poly(0) > $1)
puts(word_poly(0) >= $1)
puts(word_poly(0).eql?($1))
puts(word_poly(0).equal?($1))

puts(word_poly(0) == $0)
puts(word_poly(0) != $0)
puts(word_poly(0) == `printf bc`)
puts(word_poly(0) != `printf bc`)
puts(word_poly(0) === `printf bc`)
puts((word_poly(0) <=> `printf bc`) == 0)
puts(`printf bc` == word_poly(0))

pt = ValPt.new(1)
q = Rational(5, 2)
puts(word_poly(0) == pt)
puts(word_poly(0) == q)
puts(word_poly(0) == [1, 2])
puts($1 == [1, 2])
puts(pt == [1, 2])

flag = true
puts(flag && word_poly(0) == $1)
def check_default_bt(ok = (word_poly(0) == `printf bc`)) = ok
def check_default_p0(ok = (word_poly(0) == $0)) = ok
puts(check_default_bt)
puts(check_default_p0)

b = "b"
tag = "c"
puts((b + "c") == `printf bc`)
puts((b + "c") != `printf zz`)
puts((b + "c") === `printf bc`)
puts(((b + "c") <=> `printf bc`) == 0)
puts((b + "c") < `printf bd`)
puts(((b + "c") <=> "b#{tag}") == 0)
puts((b + "c") < "b#{"d"}")

# (e) `case` subject surviving user `<=>` / `ObjRange` / `self.===` that drops its param
k1 = DropCmp.new(1)
k2 = DropCmp.new(2)
case DropCmp.new(2)
when k1 then puts "wrong"
when k2 then puts "cmp drop stmt"
else puts "no match"
end

puts(case DropCmp.new(2)
     when k1 then "wrong"
     when k2 then "cmp drop expr"
     else "no match"
     end)

r1 = DropCmp.new(0)..DropCmp.new(1)
r2 = DropCmp.new(2)..DropCmp.new(3)
case DropCmp.new(2)
when r1 then puts "wrong"
when r2 then puts "obj range drop"
else puts "no match"
end

case DropCmp.new(2)
when DropClassMiss then puts "wrong"
when DropClassHit then puts "cmethod drop"
else puts "no match"
end
