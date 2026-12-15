# The inherited hook answers some names and passes the rest to BasicObject.
# Missing readers run before the RHS, missing writers only after it.
class Object
  def method_missing(name, *args)
    p name
    return 17 if name == :known
    return :ignored if name == :known=
    super
  end
end
class Reader
  attr_reader :x, :known
end
class Writer
  attr_writer :x, :known
end

r = Reader.new
w = Writer.new
p(w.known ||= raise("unreachable"))
p(r.known ||= 9)
p r.known
p(r.x &&= raise("unreachable"))
begin
  r.x ||= (puts "rhs"; 1)
rescue NoMethodError => e
  p e.name, e.args, e.message, e.receiver.equal?(r)
end
p r.x
begin
  w.x ||= raise("unreachable")
rescue NoMethodError => e
  p e.name, e.args, e.message, e.receiver.equal?(w)
end

# The same hook must describe main differently from an ordinary instance.
begin
  method_missing(:absent)
rescue NoMethodError => e
  p e.message
end
