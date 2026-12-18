# Protocol dispatch can run on the same instance before and after the
# hook is defined. The default hash before the definition is unspecified.
class NumberKey
end

key = NumberKey.new
def probe(x)
  h = {x => 1}
  p h[x]
  begin
    p 3 + x
  rescue TypeError
    puts "no coercion"
  end
end

probe(key)
class NumberKey
  private
  def hash
    puts "hash"
    123
  end
  public :hash

  def coerce(x)
    [x, 7]
  end
end
probe(key)

class NumberKey
  undef_method :coerce
end
probe(key)
