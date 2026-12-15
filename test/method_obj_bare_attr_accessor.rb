# method(:y) and method(:y=) with no receiver, in an instance method of a
# class whose y is an attribute, capture self's reader and writer.
class K
  attr_accessor :y
  def y2=(v); @y = v * 2; end
  def viam = method(:y=)
  def via2 = method(:y2=)
  def viar = method(:y)
  def plain = method(:show)
  def show(a = 1) = "show #{a} #{@y}"
end
k = K.new
m = k.viam
m.call(5)
p k.y
k.via2.call(4)
p k.y
p k.viar.call
p k.plain.call(3)
p k.method(:y=).call(9), k.y
p m.name, m.arity, m.owner
class Sub < K
  attr_writer :z
  def wz = method(:z=)
  def rz = @z
  def blk = [1].map { method(:y) }[0]
end
s = Sub.new
s.wz.call(7)
p s.rz
s.y = 3
p s.blk.call
