# A nullable Integer and a boxed one both reach the yielding ==.
class Integer
  def ==(other)
    block_given? ? yield(other) : false
  end
end
v = [3]
p(v[0] != 3)
x = [3, "x"][0]
p(x == 3)
