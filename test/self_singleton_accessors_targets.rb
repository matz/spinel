# Which method a call of such an accessor names, where a subclass has a def of the name: a class with no object of its own,
# one with objects, and a receiver known to be of one class.
class Nx
  def on(v)
    class << self; attr_accessor :cur; end
    @cur = v
  end
end
class Ny < Nx
  def cur = "cur!"
end
class Nz < Nx
  def cur = "z"
end
a = ARGV.empty? ? Ny.new : Nz.new
p a.cur
a.on(3)
p a.cur
b = [Ny.new, Nz.new].last
p b.cur
def cur_of(o) = o.cur
p cur_of(a), cur_of(b)
class Tx
  def on(v)
    class << self; attr_accessor :to_s, :cur; end
    @to_s = v
    @cur = v
  end
  def me = to_s
end
class Ty < Tx
  def to_s = "Ty!"
  def cur = "cur!"
end
q = ARGV.empty? ? Ty.new : Tx.new
p q.to_s, q.cur, q.me, "#{q}"
q.on("3")
p q.to_s, q.cur, q.me, "#{q}"
r = ARGV.size == 0 ? Tx.new : Ty.new
p r.to_s == "Ty!"
r.on("4")
p r.to_s, r.cur, r.me
class Kx
  def on(v)
    class << self; attr_accessor :to_s; end
    @to_s = v
  end
end
class Ky < Kx
  def to_s = "Ky!"
end
q = Kx.new
q.on(3)
p q.to_s
