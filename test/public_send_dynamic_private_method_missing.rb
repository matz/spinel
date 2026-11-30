# public_send with a name known at run time, of a private or protected
# method or accessor of a class that defines method_missing: method_missing
# is called, as for a literal name, and a send calls the method.
class K
  def method_missing(n, *a) = super(:other)
  private def hidden = 1
  protected def prot = 2
  private def other = 3
end
class M
  def method_missing(n, *a) = [:mm, n, a]
  private def hidden = 1
  protected def prot = 2
  def inside(m) = public_send(m)
end
obj = K.new
[:hidden, :prot, :absent].each do |m|
  begin
    obj.public_send(m)
  rescue NoMethodError => e
    p [m, e.message]
  end
end
[:hidden, :prot].each { |m| p M.new.public_send(m, 1), M.new.send(m), M.new.inside(m) }
x = [M.new, 5][ARGV.size]
[:hidden].each { |m| p x.public_send(m) }
class N
  def method_missing(n, *a) = [:mm, n]
  attr_reader :r
  private :r
  attr_accessor :w
  protected :w
  def initialize = (@r = 1; @w = 2)
end
[:r, :w].each { |m| p N.new.public_send(m), N.new.send(m) }
class Wr
  def method_missing(n, *a) = [:mm, n, a]
  attr_writer :w
  private :w=
  attr_accessor :v
  protected :v=
end
[:w=, :v=].each { |m| p Wr.new.public_send(m, 5), Wr.new.send(m, 6) }
class Pm
  def method_missing(n, *a) = [:mm, n]
  private def hidden = 1
end
class Qp
  def hidden = 2
end
[Pm.new, Qp.new].each { |o| [:hidden].each { |m| p o.public_send(m) } }
