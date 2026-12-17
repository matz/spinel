# spinel: reject-subclass: include of the builtin module Comparable in code of a class or module body that may not run
# An include of a builtin module in code of a class body that may not run
# (here a loop that runs no time) would leave the ancestry and the module's
# methods answering as if it had run: refused.
class Box
  n = 0
  while n < 0
    n += 1
    include Comparable
  end
  def <=>(o) = 0
end
p Box.include?(Comparable)
p Box.new == Box.new
