# A method a module undefines is not the class's when the class extends the
# module: the class side's lookup stops at the undef and the class's
# method_missing answers, as in CRuby. A method the module defines again
# after its undef, and one it leaves alone, come over as before.
module Gone
  def hi = :gone
  undef hi
  def again = :first
  undef again
  def again = :again
  def kept = :kept
end
class L
  extend Gone
  def self.method_missing(n, *a) = [:hook, n]
end
p L.hi
p L.again
p L.kept
