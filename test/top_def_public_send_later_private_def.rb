# A public_send on self in a top-level def of a private top-level def that
# is defined after the method: once the def has run, the call raises the
# private method's NoMethodError naming the receiver, on main and on any
# other self, also where its value is a yield's
def priv(x) = [:priv, self.class, x]
def a2(n) = [public_send(n, 1), (public_send(:priv, 2) rescue :raised)]
def a5 = public_send(:later, 4)
def tr = yield rescue $!.message
p tr { "s".send(:a2, :priv) }, tr { a2(:priv) }
def later(x) = [:later, self.class, x]
p tr { :q.send(:a5) }, tr { a5 }, tr { 3.send(:a5) }
