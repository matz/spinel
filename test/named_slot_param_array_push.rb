# A class or global variable written a method's Array parameter holds
# the caller's Array: a push of another kind through it lands there.
class H
  def keep(a) = (@@h = a; @@h << 1)
end
buf = [0.0]
H.new.keep(buf)
p buf, buf.size

def keep_g(a) = ($g = a; $g << "s")
b2 = [1, 2]
keep_g(b2)
p b2
