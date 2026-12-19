Row = Struct.new(:x)
class << Row
  alias saved []
  protected :saved
  def method_missing(*args) = :denied
  def run = public_send(:saved, 7)
  def explicit = self.public_send(:saved, 7)
end
p Row.run
p Row.explicit
