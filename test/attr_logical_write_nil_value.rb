# `self.x &&= nil` through a reader and a writer the program writes answers
# the nil it assigns, not the 0 of an Integer slot.
class Tally
  def count = @count.to_i
  def count=(value)
  end
  def clear
    self.count &&= nil
  end
  def set5 = (self.count &&= 5)
  def keep = (self.count ||= nil)
end
t = Tally.new
p t.clear
p t.set5
p t.keep
v = t.clear
p v.nil?
