# --emit-rbs writes a method name past ASCII quoted (def `café`:), which
# --rbs reads back, and leaves out an ivar or a class RBS cannot spell.
class Révision
  def n = 1
end
class Revision
  def initialize = (@ça = 5)
  def café = @ça + 2
  def self.thé(x) = x * 2
  def größe?(s) = s.size > 2
end
def été(x) = x + 1
p Révision.new.n
p Revision.new.café
p Revision.thé(4)
p Revision.new.größe?("abc")
p été(2)
