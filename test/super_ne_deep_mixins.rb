# spinel: share
# A module that Comparable, Enumerable or Kernel includes does not stand in the
# way of a `super` from `!=` unless one of the modules under it gives a `!=`,
# however many there are, under a condition or not, each of them met once.
module M0
  def depth = 12
  def ==(o) = (puts "M0 asked"; true)
end
module M1
  include M0
end
module M2
  include M1 if ARGV.empty?
end
module M3
  include M2
end
module M4
  include M3
end
module M5
  include M4
end
module M6
  include M5
end
module M7
  include M6
end
module M8
  include M7
end
module M9
  include M8
end
module M10
  include M9
end
module M11
  include M10
end
module M12
  include M11
end
module Side
  include M12
  include M3
end
module Comparable
  include M12
end
module Enumerable
  include Side
end
module Kernel
  include M11
end
class Stamp < Time
  def !=(o) = super
end
class List < Array
  def !=(o) = super
end
class Table < Hash
  def ==(o) = (puts "Table asked"; false)
  def !=(o) = super
end
p Stamp.at(0) != Time.at(0), Stamp.at(0) != 1
p List.new([1]) != [1], List.new([1]) != [2]
p Table.new != {}, Table.new.method(:!=).call(1)

# BasicObject's own `!=` comes ahead of one that it includes.
module Hits
  def !=(o) = :hit
end
class BasicObject
  include ::Hits
end
p List.new([1]) != [1]
