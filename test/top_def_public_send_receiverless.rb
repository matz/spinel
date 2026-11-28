# A receiverless public_send in a top-level method that runs on another
# object is self.public_send: it reaches only a method open to that
# object, and a private top-level def raises NoMethodError naming the
# receiver, as on main.

def priv = [:priv, self.class]
def priv1(x) = [:priv1, x, self.class]
public def pub(x) = [:pub, x, self.class]
def ps4 = public_send(:priv)
def ps6(x) = public_send(:priv1, x)
def ps7 = [1].map { public_send(:priv) }
def ps9 = public_send(:pub, 2)
def sd = send(:priv)
def lvl2 = ps4
def lvl3 = lvl2

class K
  def priv = [:kpriv, self.class]
end
class KP
  private def priv = :kp
end
class L
  def go = public_send(:priv)
  def go2 = public_send(:pub, 3)
end

def try = yield
def try_msg
  yield
rescue NoMethodError => e
  e.message
end

p try_msg { 3.send(:ps4) }
p try_msg { ps4 }
p try_msg { nil.send(:ps4) }
p try_msg { [1, "a"][1].send(:ps4) }
p try_msg { :s.send(:ps6, 1) }
p try_msg { 2.5.send(:lvl3) }
p try_msg { lvl3 }
p try_msg { 3.send(:ps7) }
p try_msg { KP.new.send(:ps7) }
p try_msg { L.new.go }
p try { K.new.send(:ps4) }
p try { KP.new.send(:sd) }
p try { 3.send(:sd) }
p try { 5.send(:ps9) }
p try { ps9 }
p try { L.new.go2 }
p [try_msg { "a".send(:ps4) }, try_msg { 1.send(:ps4) }]
