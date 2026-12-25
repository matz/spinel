# `::Impl = v` (and `Object::Impl = v`) is a write of Impl, so `class T < Impl`
# follows it as it does `Impl = v`: a builtin, or a class of the program.
class Base
  def hi = "hi"
  def self.make = 2
end

::Impl = Base
class Sub < Impl; end
p Sub.new.hi, Sub.make, Sub.superclass

Object::Other = Base
class SubOther < ::Other; end
p SubOther.new.hi, SubOther.superclass

module Holder
  ::Kept = Array
end
class List < Kept; end
list = List.new
list << 1
p list.size, list, List.superclass

::Table = Hash
class Named < Table; end
named = Named.new
named[:a] = 1
p named, Named.superclass
