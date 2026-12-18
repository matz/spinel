Row = Struct.new(:value)
class << Row
  alias saved []
end
class Other
  def self.send(name, value) = :private_body
  private_class_method :send
  def self.method_missing(name, *args) = [name, args]
end
class Child < Other
end
class Third
  def self.send(name, value) = :public_body
end
def build(k)
  k.send(:saved, 1)
end
p build(Row)
p build(Other)
p build(Third)
p build(Child)
