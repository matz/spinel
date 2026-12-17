# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_str, which the program redefines, is not supported
class Symbol
  def to_str = "UTF-8"
end
module Sandbox
  module Encoding
    UTF_8 = :name
  end
  def self.run
    p [300, "z"].first.chr(Encoding::UTF_8)
  end
end
Sandbox.run
