class Other
  def tag = :other
end
Row = Struct.new(:x)
class << Row
  alias saved []
  private :saved
  def method_missing(name, value) = value
end
k = Row
p k.saved(Other.new).tag
p Row.public_send(:saved, Other.new).tag
