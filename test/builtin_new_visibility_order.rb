class String
end
p String.new("before")

class String
  private_class_method :new
end
begin
  p String.new(p("hidden"))
rescue NoMethodError => e
  p e.name
end

class String
  public_class_method :new
end
p String.new("after")

items = Array.new
class Array
  private_class_method :new
end
begin
  p Array.new
rescue NoMethodError => e
  p e.name
end

begin
  items = Array.new
  p items
rescue NoMethodError => e
  p e.name
end

class Array
  public_class_method :new
end
p Array.new(2, 1)

$cache = Hash.new(7)
$cache[:x] = 4
class Hash
  private_class_method :new
end
begin
  $cache = Hash.new(8)
rescue NoMethodError => e
  p e.name
end
class Hash
  public_class_method :new
end
p $cache[:x], $cache[:y]
