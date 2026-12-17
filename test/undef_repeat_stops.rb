class Ordered
  include Enumerable
  def a = 1
  def b = 2
  def read
    p b
  rescue NameError => e
    p e.name
  end
  def self.method_undefined(name)
    p name
    Ordered.new.read
  end
  def run
    sum()
  rescue NameError => e
    p e.name
  end
end
Ordered.new.read
begin
  class Ordered
    undef a, b, b, sum
  end
rescue NameError => e
  p e.name
  p e.receiver == Ordered
end
Ordered.new.run
