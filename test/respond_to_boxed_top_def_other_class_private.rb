# respond_to? on a boxed value answers a top-level def as Object's method,
# where another class has a private method of the name.
public def pub_tk = :pub
def priv_tk = :priv
class D; end
class G
  private def pub_tk = 2
  def priv_tk = 3
end
class H
  def pub_tk = 4
end
vals = [D.new, G.new, H.new, "s", 1, nil, :sym, [1], D]
vals.each do |v|
  x = [v, 1][0]
  p [x.respond_to?(:pub_tk), x.respond_to?(:pub_tk, true), x.respond_to?(:priv_tk), x.respond_to?(:priv_tk, true)]
end
p [D, []][0].new.respond_to?(:pub_tk)
