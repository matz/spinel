class C
  def initialize(c = {1 => 0})
    @c = c
  end
  def bump(k)
    @c[k] += 1
  end
end
o = C.new
begin
  p o.bump(2)
rescue NoMethodError => e
  p e.class
end
