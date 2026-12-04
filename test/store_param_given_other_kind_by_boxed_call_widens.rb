# A method's store of its parameter into a typed Array, where a call on a
# receiver of more than one class passes the parameter a value of another
# kind: the Array is built as the general one for []=, fill and a splice,
# as it is for <<.
class K
  def put(v) = (a = [1.0]; a[0] = v; a)
  def fil(v) = (a = [1.0]; a.fill(v))
  def spl(v) = (a = [1.0]; a[0, 1] = v; a)
  def sp2(v) = (a = [1.0]; a[0, 1] = v; a)
  def ins(v) = (a = [1]; a[0] = v; a)
  def psh(v) = (a = [1.0]; a << v)
end
p K.new.put(3.0)
p [K.new, 1][0].put("s")
p [K.new, 1][0].put(:s)
p K.new.fil(3.0)
p [K.new, 1][0].fil("s")
p K.new.spl(3.0)
p [K.new, 1][0].spl("s")
p [K.new, 1][0].sp2([2.5, 3.5])
p K.new.ins(3)
p [K.new, 1][0].ins(2.5)
p K.new.psh(2.0)
p [K.new, 1][0].psh("s")
def id(v) = v
id(1)
p id(K).new.put("t")
v = [[2.0], 1][0]
b = [1.0]
b[0, 1] = v
p b
