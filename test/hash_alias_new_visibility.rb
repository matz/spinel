module Store
  Hash = ::Hash
end
$cache = Store::Hash.new(7)
$cache[:x] = 4
p $cache[:z]
class Hash
  private_class_method :new
end
begin
  $cache = Store::Hash.new(p(3), capacity: p(5))
rescue NoMethodError => e
  p e.name
end
p $cache[:x]
class Hash
  public_class_method :new
end
$cache = Store::Hash.new(9)
p $cache[:z]
class Hash
  class << self
    undef new
  end
end
begin
  $cache = Store::Hash.new(p(6))
rescue NoMethodError => e
  p e.name
end
p $cache[:z]
