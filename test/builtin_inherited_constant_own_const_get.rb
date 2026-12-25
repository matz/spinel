# A const_get the program defines on a builtin class is the one called, for a
# constant the class inherits too.
class Numeric; Q = 4; end
class Integer
  def self.const_get(name) = "custom #{name}"
end
p Integer.const_get(:Q)
p Integer::Q
