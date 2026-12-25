# A builtin's reopened operator reads a constant assigned after its call.
class Integer
  def <<(other) = CeboLate.at(other)
end

module CeboLate
  def self.at(k) = defined?(LATE) ? k + LATE : -1
end

CEBO_SIZE = 1 << 8

module CeboLate
  LATE = 5
end
p CEBO_SIZE, 1 << 8
