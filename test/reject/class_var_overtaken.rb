# spinel: reject-unsupported: class variable @@rule of Olympians is overtaken by Gods
# A class variable a superclass and an included module each hold: CRuby
# raises RuntimeError where the class reads it.
class Gods
  @@rule = "Uranus"
end
module Olympians
  @@rule = "Zeus"
end
class Titans < Gods
  include Olympians
  def ruler = @@rule
end
p Titans.new.ruler
