# A method added to Rational answers respond_to? for a Rational alone.
class Rational
  def half_of = self / 2
  def twin = 1
end

class Complex
  def twin = 2
end

class Box
end

p :a.respond_to?(:half_of)
p Object.new.respond_to?(:half_of)
p Box.new.respond_to?(:half_of)
p 3.respond_to?(:half_of)
p nil.respond_to?(:half_of)
p Rational(1, 2).respond_to?(:half_of)
p Rational(1, 2).respond_to?(:twin)
p Complex(1, 2).respond_to?(:twin)
p 3.respond_to?(:twin)
p Box.new.respond_to?(:twin)

mixed = [1, :a, Rational(1, 3), "s", nil, Box.new, Complex(1, 1)]
p mixed.map { |v| v.respond_to?(:half_of) }
p mixed.map { |v| v.respond_to?(:twin) }
p Rational(1, 2).half_of

# The name held in a variable or passed in: the guard class's own values
# answer it, as the literal form does.
require "date"
class Regexp; def rx_m = 1; end
class Proc; def pr_m = 2; end
class Date; def dt_m = 3; end
class DateTime; def dtt_m = 4; end
class Complex; def cx_m = 5; end
class Date; def shared = 6; end
class Rational; def shared = 7; end

VALS = [3, :a, nil, "s", Box.new, Rational(1, 2), Complex(1, 2), /x/, proc {}, Date.new(2020, 1, 1),
        DateTime.new(2020, 1, 1)]

def row(name) = VALS.map { |v| v.respond_to?(name) }
def row_sym(v, name) = v.respond_to?(name)

%i[half_of twin rx_m pr_m dt_m dtt_m cx_m shared].each do |name|
  p [name, row(name)]
end

n = :half_of
p Rational(3, 4).respond_to?(n)
p 3.respond_to?(n)
n = :shared
p Rational(3, 4).respond_to?(n), Date.new(2020, 1, 1).respond_to?(n), 3.respond_to?(n)
p row_sym(Complex(1, 1), :cx_m), row_sym(3, :cx_m)
p row_sym(/y/, :rx_m), row_sym(proc {}, :pr_m), row_sym(DateTime.new(2020, 1, 1), :dt_m)
