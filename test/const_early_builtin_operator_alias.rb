# An alias in the reopening makes a new name the operator.
class Integer
  def cebl_late(other) = CeblLate.at(other)
  alias << cebl_late
end

module CeblLate
  def self.at(k) = defined?(LATE) ? k + LATE : -1
end

CEBL_SIZE = 1 << 8

module CeblLate
  LATE = 5
end
p CEBL_SIZE, 1 << 8
