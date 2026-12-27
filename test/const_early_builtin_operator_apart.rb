# ...beside reopenings of new names only, one of them of the same class.
class String
  def ceba_twice = self * 2
end

class Integer
  def ceba_double = self * 2
end

class String
  def +(other) = CebaLate.at(other)
end

module CebaLate
  def self.at(s) = defined?(TAIL) ? "#{s}#{TAIL}" : "early"
end

CEBA_WORD = "a" + "b"

module CebaLate
  TAIL = "!"
end
puts CEBA_WORD, "a" + "b", "c".ceba_twice, 4.ceba_double
