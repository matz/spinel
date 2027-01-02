# In a method, public_send of a Kernel function's name calls a public method
# of that name the object has though no def of the program's shows it: a
# Struct or Data member, a builtin module's, one a module's word opens, or a
# public method a Kernel reopening defines.
module Kernel
  def rand(*) = :mine
end
Row = Struct.new(:format)
class Row
  def go = public_send(:format)
end
Item = Data.define(:p)
class Item
  def go = public_send(:p)
end
class Quiet
  include Warning
  def go = public_send(:warn, "w")
end
module Loud
  public :sleep
end
class Napper
  include Loud
  def go = public_send(:sleep, 0)
end
class Plain
  def go = public_send(:rand, 1)
  def no = public_send(:puts, "x")
  def self.go = public_send(:rand, 1)
end

p Row.new("f").go
p Item.new(p: 2).go
p Quiet.new.go
p Napper.new.go
p Plain.new.go, Plain.go
begin
  Plain.new.no
rescue NoMethodError => e
  p [e.name, e.message]
end
