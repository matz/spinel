# A String subclass that defines <=>: <, <=, >, >=, between?, clamp, sort, max and min
# compare through it; == and eql? do not.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue ArgumentError => e
  puts "#{label}: ArgumentError: #{e.message}"
end

class CmpOne < String
  def <=>(o) = 1
end

class CmpNeg < String
  def <=>(o) = -1
end

class CmpZero < String
  def <=>(o) = 0
end

class CmpNil < String
  def <=>(o) = nil
end

a = CmpOne.new("a")
b = CmpOne.new("b")
a2 = CmpOne.new("a")
puts "== CmpOne"
t("a<a2") { a < a2 }
t("a<=a2") { a <= a2 }
t("a>b") { a > b }
t("a>=b") { a >= b }
t("a==a2") { a == a2 }
t("a<str") { a < "b" }
t("a>str") { a > "b" }
t("str<a") { "b" < a }
t("str>a") { "b" > a }
t("a<=>b") { a <=> b }
t("between") { a.between?("x", "y") }
t("between2") { a.between?(b, b) }
t("clamp") { a.clamp(b, b).to_s }
t("sort") { [b, a].sort.map(&:to_s) }
t("max") { [b, a].max.to_s }
t("min") { [b, a].min.to_s }
t("minmax") { [b, a].minmax.map(&:to_s) }
t("sort block") { [b, a, a2].sort { |x, y| x <=> y }.map(&:to_s) }
t("eql") { a.eql?(a2) }
t("a==str") { a == "a" }
t("str==a") { "a" == a }

a = CmpNeg.new("a")
b = CmpNeg.new("b")
a2 = CmpNeg.new("a")
puts "== CmpNeg"
t("a<a2") { a < a2 }
t("a<=a2") { a <= a2 }
t("a>b") { a > b }
t("a>=b") { a >= b }
t("a==a2") { a == a2 }
t("a<str") { a < "b" }
t("a>str") { a > "b" }
t("str<a") { "b" < a }
t("str>a") { "b" > a }
t("a<=>b") { a <=> b }
t("between") { a.between?("x", "y") }
t("between2") { a.between?(b, b) }
t("clamp") { a.clamp(b, b).to_s }
t("sort") { [b, a].sort.map(&:to_s) }
t("max") { [b, a].max.to_s }
t("min") { [b, a].min.to_s }
t("minmax") { [b, a].minmax.map(&:to_s) }
t("sort block") { [b, a, a2].sort { |x, y| x <=> y }.map(&:to_s) }
t("eql") { a.eql?(a2) }
t("a==str") { a == "a" }
t("str==a") { "a" == a }

a = CmpZero.new("a")
b = CmpZero.new("b")
a2 = CmpZero.new("a")
puts "== CmpZero"
t("a<a2") { a < a2 }
t("a<=a2") { a <= a2 }
t("a>b") { a > b }
t("a>=b") { a >= b }
t("a==a2") { a == a2 }
t("a<str") { a < "b" }
t("a>str") { a > "b" }
t("str<a") { "b" < a }
t("str>a") { "b" > a }
t("a<=>b") { a <=> b }
t("between") { a.between?("x", "y") }
t("between2") { a.between?(b, b) }
t("clamp") { a.clamp(b, b).to_s }
t("sort") { [b, a].sort.map(&:to_s) }
t("max") { [b, a].max.to_s }
t("min") { [b, a].min.to_s }
t("minmax") { [b, a].minmax.map(&:to_s) }
t("sort block") { [b, a, a2].sort { |x, y| x <=> y }.map(&:to_s) }
t("eql") { a.eql?(a2) }
t("a==str") { a == "a" }
t("str==a") { "a" == a }

a = CmpNil.new("a")
b = CmpNil.new("b")
a2 = CmpNil.new("a")
puts "== CmpNil"
t("a<a2") { a < a2 }
t("a<=a2") { a <= a2 }
t("a>b") { a > b }
t("a>=b") { a >= b }
t("a==a2") { a == a2 }
t("a<str") { a < "b" }
t("a>str") { a > "b" }
t("str<a") { "b" < a }
t("str>a") { "b" > a }
t("a<=>b") { a <=> b }
t("between") { a.between?("x", "y") }
t("between2") { a.between?(b, b) }
t("clamp") { a.clamp(b, b).to_s }
t("sort") { [b, a].sort.map(&:to_s) }
t("max") { [b, a].max.to_s }
t("min") { [b, a].min.to_s }
t("minmax") { [b, a].minmax.map(&:to_s) }
t("sort block") { [b, a, a2].sort { |x, y| x <=> y }.map(&:to_s) }
t("eql") { a.eql?(a2) }
t("a==str") { a == "a" }
t("str==a") { "a" == a }

puts "== no blocks"
a = CmpOne.new("a")
b = CmpOne.new("b")
a2 = CmpOne.new("a")
puts "== CmpOne"
begin
  puts "a<a2: #{(a < a2).inspect}"
rescue ArgumentError => e
  puts "a<a2: ArgumentError: #{e.message}"
end
begin
  puts "a<=a2: #{(a <= a2).inspect}"
rescue ArgumentError => e
  puts "a<=a2: ArgumentError: #{e.message}"
end
begin
  puts "a>b: #{(a > b).inspect}"
rescue ArgumentError => e
  puts "a>b: ArgumentError: #{e.message}"
end
begin
  puts "a>=b: #{(a >= b).inspect}"
rescue ArgumentError => e
  puts "a>=b: ArgumentError: #{e.message}"
end
begin
  puts "a<str: #{(a < "b").inspect}"
rescue ArgumentError => e
  puts "a<str: ArgumentError: #{e.message}"
end
begin
  puts "a>str: #{(a > "b").inspect}"
rescue ArgumentError => e
  puts "a>str: ArgumentError: #{e.message}"
end
begin
  puts "a<=>b: #{(a <=> b).inspect}"
rescue ArgumentError => e
  puts "a<=>b: ArgumentError: #{e.message}"
end
begin
  puts "a==a2: #{(a == a2).inspect}"
rescue ArgumentError => e
  puts "a==a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=a2: #{(a != a2).inspect}"
rescue ArgumentError => e
  puts "a!=a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=str: #{(a != "a").inspect}"
rescue ArgumentError => e
  puts "a!=str: ArgumentError: #{e.message}"
end
begin
  puts "eql: #{(a.eql?(a2)).inspect}"
rescue ArgumentError => e
  puts "eql: ArgumentError: #{e.message}"
end
begin
  puts "between: #{(a.between?("x", "y")).inspect}"
rescue ArgumentError => e
  puts "between: ArgumentError: #{e.message}"
end
begin
  puts "between2: #{(a.between?(b, b)).inspect}"
rescue ArgumentError => e
  puts "between2: ArgumentError: #{e.message}"
end
begin
  puts "clamp: #{(a.clamp(b, b).to_s).inspect}"
rescue ArgumentError => e
  puts "clamp: ArgumentError: #{e.message}"
end
begin
  puts "sort: #{([b, a].sort.map(&:to_s)).inspect}"
rescue ArgumentError => e
  puts "sort: ArgumentError: #{e.message}"
end
begin
  puts "max: #{([b, a].max.to_s).inspect}"
rescue ArgumentError => e
  puts "max: ArgumentError: #{e.message}"
end
begin
  puts "min: #{([b, a].min.to_s).inspect}"
rescue ArgumentError => e
  puts "min: ArgumentError: #{e.message}"
end

a = CmpNeg.new("a")
b = CmpNeg.new("b")
a2 = CmpNeg.new("a")
puts "== CmpNeg"
begin
  puts "a<a2: #{(a < a2).inspect}"
rescue ArgumentError => e
  puts "a<a2: ArgumentError: #{e.message}"
end
begin
  puts "a<=a2: #{(a <= a2).inspect}"
rescue ArgumentError => e
  puts "a<=a2: ArgumentError: #{e.message}"
end
begin
  puts "a>b: #{(a > b).inspect}"
rescue ArgumentError => e
  puts "a>b: ArgumentError: #{e.message}"
end
begin
  puts "a>=b: #{(a >= b).inspect}"
rescue ArgumentError => e
  puts "a>=b: ArgumentError: #{e.message}"
end
begin
  puts "a<str: #{(a < "b").inspect}"
rescue ArgumentError => e
  puts "a<str: ArgumentError: #{e.message}"
end
begin
  puts "a>str: #{(a > "b").inspect}"
rescue ArgumentError => e
  puts "a>str: ArgumentError: #{e.message}"
end
begin
  puts "a<=>b: #{(a <=> b).inspect}"
rescue ArgumentError => e
  puts "a<=>b: ArgumentError: #{e.message}"
end
begin
  puts "a==a2: #{(a == a2).inspect}"
rescue ArgumentError => e
  puts "a==a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=a2: #{(a != a2).inspect}"
rescue ArgumentError => e
  puts "a!=a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=str: #{(a != "a").inspect}"
rescue ArgumentError => e
  puts "a!=str: ArgumentError: #{e.message}"
end
begin
  puts "eql: #{(a.eql?(a2)).inspect}"
rescue ArgumentError => e
  puts "eql: ArgumentError: #{e.message}"
end
begin
  puts "between: #{(a.between?("x", "y")).inspect}"
rescue ArgumentError => e
  puts "between: ArgumentError: #{e.message}"
end
begin
  puts "between2: #{(a.between?(b, b)).inspect}"
rescue ArgumentError => e
  puts "between2: ArgumentError: #{e.message}"
end
begin
  puts "clamp: #{(a.clamp(b, b).to_s).inspect}"
rescue ArgumentError => e
  puts "clamp: ArgumentError: #{e.message}"
end
begin
  puts "sort: #{([b, a].sort.map(&:to_s)).inspect}"
rescue ArgumentError => e
  puts "sort: ArgumentError: #{e.message}"
end
begin
  puts "max: #{([b, a].max.to_s).inspect}"
rescue ArgumentError => e
  puts "max: ArgumentError: #{e.message}"
end
begin
  puts "min: #{([b, a].min.to_s).inspect}"
rescue ArgumentError => e
  puts "min: ArgumentError: #{e.message}"
end

a = CmpZero.new("a")
b = CmpZero.new("b")
a2 = CmpZero.new("a")
puts "== CmpZero"
begin
  puts "a<a2: #{(a < a2).inspect}"
rescue ArgumentError => e
  puts "a<a2: ArgumentError: #{e.message}"
end
begin
  puts "a<=a2: #{(a <= a2).inspect}"
rescue ArgumentError => e
  puts "a<=a2: ArgumentError: #{e.message}"
end
begin
  puts "a>b: #{(a > b).inspect}"
rescue ArgumentError => e
  puts "a>b: ArgumentError: #{e.message}"
end
begin
  puts "a>=b: #{(a >= b).inspect}"
rescue ArgumentError => e
  puts "a>=b: ArgumentError: #{e.message}"
end
begin
  puts "a<str: #{(a < "b").inspect}"
rescue ArgumentError => e
  puts "a<str: ArgumentError: #{e.message}"
end
begin
  puts "a>str: #{(a > "b").inspect}"
rescue ArgumentError => e
  puts "a>str: ArgumentError: #{e.message}"
end
begin
  puts "a<=>b: #{(a <=> b).inspect}"
rescue ArgumentError => e
  puts "a<=>b: ArgumentError: #{e.message}"
end
begin
  puts "a==a2: #{(a == a2).inspect}"
rescue ArgumentError => e
  puts "a==a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=a2: #{(a != a2).inspect}"
rescue ArgumentError => e
  puts "a!=a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=str: #{(a != "a").inspect}"
rescue ArgumentError => e
  puts "a!=str: ArgumentError: #{e.message}"
end
begin
  puts "eql: #{(a.eql?(a2)).inspect}"
rescue ArgumentError => e
  puts "eql: ArgumentError: #{e.message}"
end
begin
  puts "between: #{(a.between?("x", "y")).inspect}"
rescue ArgumentError => e
  puts "between: ArgumentError: #{e.message}"
end
begin
  puts "between2: #{(a.between?(b, b)).inspect}"
rescue ArgumentError => e
  puts "between2: ArgumentError: #{e.message}"
end
begin
  puts "clamp: #{(a.clamp(b, b).to_s).inspect}"
rescue ArgumentError => e
  puts "clamp: ArgumentError: #{e.message}"
end
begin
  puts "sort: #{([b, a].sort.map(&:to_s)).inspect}"
rescue ArgumentError => e
  puts "sort: ArgumentError: #{e.message}"
end
begin
  puts "max: #{([b, a].max.to_s).inspect}"
rescue ArgumentError => e
  puts "max: ArgumentError: #{e.message}"
end
begin
  puts "min: #{([b, a].min.to_s).inspect}"
rescue ArgumentError => e
  puts "min: ArgumentError: #{e.message}"
end

a = CmpNil.new("a")
b = CmpNil.new("b")
a2 = CmpNil.new("a")
puts "== CmpNil"
begin
  puts "a<a2: #{(a < a2).inspect}"
rescue ArgumentError => e
  puts "a<a2: ArgumentError: #{e.message}"
end
begin
  puts "a<=a2: #{(a <= a2).inspect}"
rescue ArgumentError => e
  puts "a<=a2: ArgumentError: #{e.message}"
end
begin
  puts "a>b: #{(a > b).inspect}"
rescue ArgumentError => e
  puts "a>b: ArgumentError: #{e.message}"
end
begin
  puts "a>=b: #{(a >= b).inspect}"
rescue ArgumentError => e
  puts "a>=b: ArgumentError: #{e.message}"
end
begin
  puts "a<str: #{(a < "b").inspect}"
rescue ArgumentError => e
  puts "a<str: ArgumentError: #{e.message}"
end
begin
  puts "a>str: #{(a > "b").inspect}"
rescue ArgumentError => e
  puts "a>str: ArgumentError: #{e.message}"
end
begin
  puts "a<=>b: #{(a <=> b).inspect}"
rescue ArgumentError => e
  puts "a<=>b: ArgumentError: #{e.message}"
end
begin
  puts "a==a2: #{(a == a2).inspect}"
rescue ArgumentError => e
  puts "a==a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=a2: #{(a != a2).inspect}"
rescue ArgumentError => e
  puts "a!=a2: ArgumentError: #{e.message}"
end
begin
  puts "a!=str: #{(a != "a").inspect}"
rescue ArgumentError => e
  puts "a!=str: ArgumentError: #{e.message}"
end
begin
  puts "eql: #{(a.eql?(a2)).inspect}"
rescue ArgumentError => e
  puts "eql: ArgumentError: #{e.message}"
end
begin
  puts "between: #{(a.between?("x", "y")).inspect}"
rescue ArgumentError => e
  puts "between: ArgumentError: #{e.message}"
end
begin
  puts "between2: #{(a.between?(b, b)).inspect}"
rescue ArgumentError => e
  puts "between2: ArgumentError: #{e.message}"
end
begin
  puts "clamp: #{(a.clamp(b, b).to_s).inspect}"
rescue ArgumentError => e
  puts "clamp: ArgumentError: #{e.message}"
end
begin
  puts "sort: #{([b, a].sort.map(&:to_s)).inspect}"
rescue ArgumentError => e
  puts "sort: ArgumentError: #{e.message}"
end
begin
  puts "max: #{([b, a].max.to_s).inspect}"
rescue ArgumentError => e
  puts "max: ArgumentError: #{e.message}"
end
begin
  puts "min: #{([b, a].min.to_s).inspect}"
rescue ArgumentError => e
  puts "min: ArgumentError: #{e.message}"
end

