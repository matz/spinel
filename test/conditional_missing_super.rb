# The inherited hook falls through to BasicObject. A missing reader
# raises before the RHS, a missing writer only after the RHS.
class Object
  def method_missing(name, *args)
    super
  end
end
class Reader
  attr_reader :x
end
class Writer
  attr_writer :x
end

r = Reader.new
p(r.x &&= raise("unreachable"))
begin
  r.x ||= (puts "rhs"; 1)
rescue NoMethodError => e
  p e.name
end
p r.x
begin
  Writer.new.x ||= raise("unreachable")
rescue NoMethodError => e
  p e.name
end
