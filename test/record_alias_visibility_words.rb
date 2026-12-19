S = Struct.new(:x)
class S
  class << self
    alias saved []
  end
  extend Enumerable
  private_class_method :saved
end
begin
  p S.saved(1)
rescue NoMethodError => e
  p e.name
end
Row = Struct.new(:x)
class << Row
  alias saved []
  def private_class_method(*args) = p(args)
end
Row.private_class_method(:saved)
p Row.saved(1).x
