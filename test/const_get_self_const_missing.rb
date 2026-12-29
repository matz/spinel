# A const_get of a name only the run knows, written with no receiver or on self
# in a class method, hands a name the class lacks to its const_missing, as one
# on the class's constant does; a subclass's call hands it the same hook, and
# the hook's super raises the NameError.
module Versions
  V1 = :one
  module_function

  def find(number)
    name = "V#{number}"
    const_get(name)
  end

  def const_missing(name)
    return [:made, name] if name =~ /\AV\d+\z/
    super
  end
end
p Versions.find(1), Versions.find(9)
begin
  Versions.find("x")
rescue NameError => e
  puts e.message
end

class Shape
  SIDES = 0
  def self.const_missing(name) = [self, name]
  def self.look(name)
    key = name.dup
    self.const_get(key)
  end
end
class Square < Shape
  SIDES = 4
end
p Shape.look("SIDES"), Square.look("SIDES")
p Shape.look("AREA"), Square.look("AREA")
