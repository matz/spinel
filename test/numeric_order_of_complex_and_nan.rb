# <, <=, > and >= of a number beside a Complex or a NaN, and what orders by
# <=> beside a Complex, boxed and with the types known. Then the same operators
# beside a value that is no number.

class Tally
  def self.t(tag)
    r = begin
      yield
    rescue NoMethodError, ArgumentError => e
      "#{e.class}: #{e.message}"
    end
    puts "#{tag}: #{r.inspect}"
  end
end

nan = Float::NAN
inf = Float::INFINITY
left = [3, 2**70, 2.5, nan, inf, 1r, (2**70) / 3r, nil]
right = [2i, Complex(3, 0), nan, 1r, 7, nil]
left.each do |a|
  next if a.nil?
  right.each do |b|
    next if b.nil?
    puts "-- #{a} #{b}"
    Tally.t("<") { a < b }
    Tally.t("<=") { a <= b }
    Tally.t(">") { a > b }
    Tally.t(">=") { a >= b }
    Tally.t("<=>") { a <=> b }
    Tally.t("max") { [a, b].max }
    Tally.t("min") { [b, a].min }
    Tally.t("sort") { [b, a].sort }
    Tally.t("between?") { a.between?(b, b) }
    Tally.t("clamp") { a.clamp(b, b) }
  end
end

puts "== types known"
Tally.t("Integer") { 3 < 2i }
Tally.t("Bignum") { 2**70 >= 2i }
Tally.t("Float") { 2.5 > Complex(3, 0) }
Tally.t("NaN") { nan <= 2i }
Tally.t("Rational") { 1r < 2i }
Tally.t("Rational and a real one") { 1r < Complex(3, 0) }
Tally.t("Rational and NaN") { 1r > nan }
Tally.t("NaN and Rational") { nan > 1r }

puts "== no number, types known"
Tally.t("Integer and Time") { 3 < Time.at(0) }
Tally.t("Integer and Proc") { 3 >= proc { 1 } }
Tally.t("Integer and Regexp") { 3 > /x/ }
Tally.t("Integer and exception") { 3 < RuntimeError.new("a") }
Tally.t("Integer and true") { 3 < true }
Tally.t("Integer and Symbol") { 3 < :a }
Tally.t("Bignum and Time") { 2**70 < Time.at(0) }
Tally.t("Float and Time") { 2.5 < Time.at(0) }
Tally.t("Float and Regexp") { 2.5 > /x/ }
Tally.t("Float and false") { 2.5 <= false }
Tally.t("Rational and String") { 1r < "a" }
Tally.t("Rational and nil") { 1r > nil }
Tally.t("Rational and Array") { 1r < [1] }
Tally.t("Rational and Class") { 1r < String }
Tally.t("Rational and Time") { 1r < Time.at(0) }
Tally.t("Complex and Integer") { 2i < 3 }
Tally.t("Complex and Complex") { 2i >= Complex(3, 0) }
Tally.t("Complex and nil") { 2i > nil }

i = 0
f = 0.0
while 1r > f && i < 10
  f += 0.25
  i += 1
end
p i, f
