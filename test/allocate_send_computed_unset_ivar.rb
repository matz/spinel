# A computed send of :allocate on a Class held in a local makes an object
# past initialize, whose unset Integer ivar reads nil
class K
  def initialize = @v = 5
  def v = @v
end
k = K
p [:allocate, :new].map { |m| k.send(m).v }
