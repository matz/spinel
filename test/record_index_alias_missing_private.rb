Row = Struct.new(:value)
class << Row
  def method_missing(name, *args) = [name, args]
  private
  def saved(n) = n + 1
end

p Row.saved(3)
p Row.public_send(:saved, 4)
p Row.send(:saved, 5)

class << Row
  alias_method :saved, :[]
end
p Row.saved(6)
