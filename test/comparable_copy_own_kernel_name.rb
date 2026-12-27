# A method added to `module Comparable` calls p bare: on a String it is the
# program's own String#p, not Kernel's.
class String
  def p(x) = "S#{x}"
end
module Comparable
  def qa = p(1)
end
puts "x".qa
