Lookup = Hash
Rows = Array

def args(*values)
  p :args
  values
end

class Hash
  private_class_method :new
end
class Array
  class << self
    protected :new
  end

  p Rows.new(*args(2))

  def self.rows
    Rows.new(*args(2, 3))
  end
end

begin
  Lookup.new(*args(1, 2))
rescue NoMethodError => error
  p error.name
end

begin
  Rows.new(*args(1, 2, 3))
rescue NoMethodError => error
  p error.name
end
p Array.rows

class Child < Array
  def self.more
    Rows.new(*args(2, 4))
  end
end
p Child.more
