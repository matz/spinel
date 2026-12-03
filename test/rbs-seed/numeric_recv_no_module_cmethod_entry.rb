# A call whose receiver holds only numbers (Numeric#truncate's
# `to_f.truncate(ndigits)`, where a subclass's to_f may answer an Integer or a
# Float) never runs a module's class method of the same name. A module that
# redefines `def self.truncate(s)` after a call of the name made the call
# plan ask the module's class side all the same, and the entry it made
# passed ndigits, an Integer, to the seeded String parameter: the program
# was refused as a seed contradiction at line 0.
# spinel: rbs-seed-run
class TruncMoney < Numeric
  def initialize(c) = @c = c
  def to_f = @c.zero? ? 0 : @c / 100.0
  def <=>(o) = to_f <=> o.to_f
end

p TruncMoney.new(1234).truncate(1)
p TruncMoney.new(1235).truncate(-1)

module TruncHelpers
  def self.truncate(s)
    s[0, 3]
  end
end
puts TruncHelpers.truncate("hello world")

module TruncHelpers
  def self.truncate(s)
    s[0, 3] + "..."
  end
end
puts TruncHelpers.truncate("hello world")
p TruncMoney.new(5678).truncate(-1)
p 3.75.truncate(1)
