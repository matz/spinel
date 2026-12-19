# An assignment call answers the value assigned, not what the setter
# returns: a typed Array's index answer that is nil reaches & | ^ through them and
# answers as nil does (an_int_nil_sensitive_use keeps it boxed).
class B
  attr_reader :v
  def x=(v)
    @v = v
    4
  end
end

a = [1, 2]
c = [0, 0]
p((c[0] = a.index(9)) | 1)
h = {}
v = (h[5] = a.index(9))
p(v | 1)
b = B.new
w = (b.x = a.index(9))
p(w | 1)
p(a.index(2) | 4)
