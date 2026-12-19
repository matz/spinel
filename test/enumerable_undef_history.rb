class E
  include Enumerable
end
class F < E
  undef reduce
end
F.new
begin
  E.new.reduce()
rescue StandardError => e
  p e.class
end

module Late
end
class C
  include Enumerable
  undef reduce
  prepend Late
  def run
    reduce()
  rescue StandardError => e
    p e.class
    p e.name
  end
end
c = C.new
c.run
module Late
  include Enumerable
end
c.run
module Late
  undef reduce
end
c.run

def apply(x)
  x.reduce(0, :+)
rescue NoMethodError => e
  p e.name
end
apply(E.new)
apply(F.new)
class E
  undef reduce
end
apply(E.new)
