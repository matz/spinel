# A visibility word of a class body runs Module's own where the module that
# overrides it is extended only further down, and the override where it is
# extended already.
module Words
  def private_class_method(*n)
    p [:called, n]
  end

  def private(*n)
    p [:private_called, n]
  end
end

class R
  def self.saved = 1
  def hid = 2
  private_class_method :saved
  private :hid
  extend Words
  private_class_method :other
  private :more
end
p((R.saved rescue :priv))
p((R.new.hid rescue :priv))

class S
  def self.saved = 1
  extend Words
  private_class_method :saved
end
p((S.saved rescue :priv))

Row = Struct.new(:x)
class << Row
  def saved(*a, **k, &b) = new(*a, **k, &b)
end
class Row
  private_class_method :saved
  extend Words
end
begin
  p Row.saved(1).x
rescue NoMethodError => e
  p e.name
end
