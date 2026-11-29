# bigdecimal/util: to_d for Integer, Float, String, Rational and nil, and
# BigDecimal#to_digits and #to_d -- bigdecimal 4.0.1's lib/bigdecimal/util.rb
# (Ruby's license or BSD-2-Clause, as the gem). Complex#to_d is left out,
# and the to_d methods call BigDecimal.__convert, the body of BigDecimal():
# a top-level method is not reachable from a method of a reopened builtin
# class in Spinel yet.
require "bigdecimal"

class Integer < Numeric
  # The Integer as a BigDecimal.
  def to_d
    BigDecimal.__convert(self, -1, true)
  end
end

class Float < Numeric
  # The Float as a BigDecimal: its shortest decimal (kept to 16 digits),
  # or rounded to precision significant digits (at most 16).
  def to_d(precision = 0)
    BigDecimal.__convert(self, BigDecimal.__digits_arg(precision), true)
  end
end

class String
  # The number at the start of the string, as BigDecimal.interpret_loosely
  # reads it; 0.0 when there is none.
  def to_d
    BigDecimal.interpret_loosely(self)
  end
end

class BigDecimal < Numeric
  # The value in plain notation ("1.5", "-0.000123"); NaN, the infinities
  # and zeros as to_s spells them.
  def to_digits
    if self.nan? || self.infinite? || self.zero?
      self.to_s
    else
      # to_i.to_s, spelled from the integer part so it holds past 64 bits
      f = self.fix
      i = f.zero? ? "0" : f.to_s("F").delete_suffix(".0")
      sp = self.frac.split
      i + "." + ("0" * -sp[3]) + sp[1]
    end
  end

  def to_d
    self
  end
end

class Rational < Numeric
  # The Rational to precision significant digits (0: as BigDecimal#/
  # carries them).
  def to_d(precision = 0)
    BigDecimal.__convert(self, BigDecimal.__digits_arg(precision), true)
  end
end

class NilClass
  def to_d
    BigDecimal.__zero(1)
  end
end
