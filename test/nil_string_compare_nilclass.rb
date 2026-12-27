# A program that gives nil the comparison keeps it for a String that is nil.
class NilClass
  include Comparable
  def <=>(o) = -1
end
class A; attr_accessor :name; end
A.new.name = "s"
o = A.new
p o.name < "x", o.name > "x", o.name <= "x", o.name >= "x"
