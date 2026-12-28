# spinel: int64
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
C = Complex(3, 0)
I = Complex(3, 1)
F = Complex(3, 0.0)
H = Complex(2.5, 0)
R = Complex(Rational(7, 2), 0)
O = Complex(9, 0)
r = (1..5)
x = (1...3)
f = (1.0..5.0)
e = (1..)
b = (..5)
n = (nil..nil)
{ C: C, I: I, F: F, H: H, R: R, O: O }.each do |k, v|
  t("int === #{k}") { r === v }
  t("excl === #{k}") { x === v }
  t("float === #{k}") { f === v }
  t("endless === #{k}") { e === v }
  t("beginless === #{k}") { b === v }
  t("all === #{k}") { n === v }
end
t("int include? C") { r.include?(C) }
t("int member? C") { r.member?(C) }
t("int cover? C") { r.cover?(C) }
t("int include? I") { r.include?(I) }
t("int cover? I") { r.cover?(I) }
t("float include? C") { f.include?(C) }
t("float cover? H") { f.cover?(H) }
t("endless include? C") { e.include?(C) }
t("beginless include? C") { b.include?(C) }
t("beginless cover? I") { b.cover?(I) }
t("str === C") { ("a".."z") === C }
t("str cover? C") { ("a".."z").cover?(C) }
a = [C, I, 3, "3", nil]
a.each { |v| t("poly === #{v.inspect}") { r === v } }
a.each { |v| t("poly include? #{v.inspect}") { r.include?(v) } }
a.each { |v| t("poly cover? #{v.inspect}") { f.cover?(v) } }
a.each do |v|
  s = case v
      when 1..5 then "in"
      else "out"
      end
  puts "case #{v.inspect}: #{s}"
end
a.each { |v| t("pattern #{v.inspect}") { v in 1..5 } }
t("grep") { a.grep(1..5) }
t("any?") { [C].any?(1..5) }
t("cmp int") { 3 <=> C }
t("cmp int im") { 3 <=> I }
t("cmp float") { 3.5 <=> C }
t("cmp rat") { Rational(1, 2) <=> C }
t("cmp big") { (2**70) <=> C }
t("cmp C int") { C <=> 5 }
# past a Float's 53 bits the real part is still compared exactly
w = Complex(9007199254740993, 0)
t("wide float") { (1.0..9007199254740992.0) === w }
t("wide int") { (1..9007199254740992) === w }
t("wide in") { (1..9007199254740993) === w }
t("nan") { (1..5) === Complex(Float::NAN, 0) }
t("rational bound") { (1..3) === Complex(Rational(7, 2), 0) }
t("float end") { (1..2.5) === Complex(Rational(5, 2), 0) }
t("float end excl") { (1...2.5) === Complex(Rational(5, 2), 0) }
t("count") { [1, Complex(2, 0), Complex(2, 1), Complex(8, 0)].count(1..5) }
t("all?") { [Complex(2, 0), Complex(3, 0.0)].all?(1..5) }
