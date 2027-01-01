class String
  def to_ary(x)
    42
  end
end
class S < String; end
a = [0, :end]
begin
  a[0, 1] = S.new("q")
rescue ArgumentError => e
  p e.message
end
p a

class T < String
  def to_ary = [7]
end
a[0..0] = T.new("z")
p a
