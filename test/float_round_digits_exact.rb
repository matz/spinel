# Float#round / floor / ceil / truncate at a positive digit count, as CRuby
# answers them: past DBL_DIG digits on the value's exact Rational (0.1 is a
# little more than a tenth, so its ceil at 15 digits steps up), the tie rules
# read off the value rather than off the scaled product, and the overflow
# and underflow guards keeping the value or answering zero.
def id(x) = x

VALS = [0.1, -0.1, 2.675, 1.005, 64.781995, -123.456, 0.0, -0.0, -1.0e-07, -0.001,
        9007199254740993.0, 4503599627370496.5, 5.0e-324, 1.0e-310, 1.7976931348623157e+308,
        0.125, Float::NAN, Float::INFINITY, -Float::INFINITY]
DIGS = [1, 2, 5, 14, 15, 16, 17, 18, 20, 300, 400]
VALS.each do |v|
  DIGS.each do |d|
    r = [:round, :floor, :ceil, :truncate].map { |m| (id(v).send(m, id(d)) rescue $!.class) }
    r << (id(v).round(id(d), half: :even) rescue $!.class)
    r << (id(v).round(id(d), half: :down) rescue $!.class)
    puts "#{v.inspect} #{d}: #{r.inspect}"
  end
end

# the same on a typed receiver and a literal digit count
p 0.1.ceil(15), 0.1.round(17), 0.1.floor(16), -0.1.floor(15), 0.1.round(16, half: :even)
p 123.456.round(30), (-123.456).round(300, half: :down), 1.0e-07.round(300, half: :even)
p 2.675.round(2), 2.675.round(2, half: :even), 0.125.round(2, half: :even), 0.375.round(2, half: :down)
p 64.781995.round(5, half: :even), 1.005.round(2, half: :up)
# a value that rounds to zero: +0.0 under the underflow guard, its own sign
# where the arithmetic answers it
p (-0.0001).round(2), (-0.001).round(2), (-0.001).round(2, half: :even), (-1.0e-07).round(5)
# the digit count is a C int
p((0.1.round(2**31) rescue $!.class), (0.0.round(2**31) rescue $!.class), (0.1.floor(id(2**31)) rescue $!.class))
p((Float::INFINITY.floor(16) rescue $!.class), (Float::NAN.ceil(15) rescue $!.class), Float::INFINITY.ceil(5))
