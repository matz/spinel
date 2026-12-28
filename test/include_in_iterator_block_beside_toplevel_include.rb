# An include in a block a literal's iterator runs at once, in a class body,
# brings the module in, also where the top level includes another module
# into Object.
module IbH
  def h = "h"
end
class IbK
  [1].each { include IbH }
end
puts IbK.new.h

class IbL
  2.times { include IbH }
end
puts IbL.new.h

module IbG
  def g = :g1
end
2.times { include IbG }
p g
