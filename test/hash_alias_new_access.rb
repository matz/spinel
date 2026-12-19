H = Hash
module Store
  Lookup = Hash
end

def build = H.new(4)

p H.new(1).default
class Hash
  private_class_method :new
end
begin
  p H.new(p(:arg))
rescue NoMethodError => e
  p e.name
end

class Hash
  public_class_method :new
end
p H.new(3).default
p build.default

class Hash
  class << self
    undef new
  end
end
begin
  p Store::Lookup.new(p(:arg))
rescue NoMethodError => e
  p e.name
end
