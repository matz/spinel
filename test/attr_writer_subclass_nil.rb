class Base; end

class Left < Base
  attr_accessor :v
  def initialize
    @v = :left
  end
end

class Right < Base
  attr_accessor :v
  def initialize
    @v = :right
  end
end

def pick(f)
  f ? Left.new : Right.new
end

b = pick(true)
puts b.v.inspect
b.v = nil
puts b.v.inspect
b.v = :updated
puts b.v.inspect
