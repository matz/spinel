Lookup = Hash

def read_default
  v = 4
  p Lookup.new(v, capacity: p(v = 2)).default
rescue NoMethodError => e
  p e.name, e.message
end

def store_hash
  @h = Hash.new(8)
  p @h.size
rescue NoMethodError => e
  p e.name
end

def read_optional(h = Lookup.new(7))
  p h.default
end

def read_size
  p Array.new.size
  p Array.new(p(2)) { |i| p i }
rescue NoMethodError => e
  p e.name, e.message
end

def check
  read_default
  store_hash
  read_size
  read_optional
rescue NoMethodError => e
  p e.name
end

check
class Hash
  private_class_method :new
end
class Array
  class << self
    protected :new
  end
end
check
p Hash.send(:new, 9).default

class Hash
  public_class_method :new
end
class Array
  public_class_method :new
end
check
