# A top-level method that answers its receiver, called on another object
# and on main from a library's top level: the host's init makes main's self
# before that code runs, so main answers itself, not an empty Object.
def who
  self
end
class K
  def k = who
  def inspect = "K"
end
p K.new.k
p who
p who.to_s
module ExtTopRecv
  #: (Integer) -> Integer
  def self.go(a) = a + 1
end
