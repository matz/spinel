# A send by a computed name on what a yielding method answers, where the
# method's parameter is also given a String (or an Integer) elsewhere: the
# value may be an object of the program's, whose methods are arms too.

class Safe
  def pub = "pub"
  def peer_secret(o) = y(o) { |v| v }.send("se" + "cret")
  private def secret = "secret"
end

def y(v) = yield(v)
y("x") { |v| v } if ARGV.size > 99

def peer(o) = y(o) { |v| v }.send("pu" + "b")
def peer_public(o) = y(o) { |v| v }.public_send("pu" + "b")
def peer_interp(o) = y(o) { |v| v }.send(:"p#{"ub"}")
def peer_method(o) = y(o) { |v| v }.method("pu" + "b").call
def peer_ary(o) = y(o) { |v| [v] }[0].send("pu" + "b")
def peer_itself(o) = y(o) { |v| v.itself }.send("pu" + "b")
def peer_local(o)
  t = y(o) { |v| v }
  t.send("pu" + "b")
end

p peer(Safe.new)
p peer_public(Safe.new)
p peer_interp(Safe.new)
p peer_method(Safe.new)
p peer_ary(Safe.new)
p peer_itself(Safe.new)
p peer_local(Safe.new)
p Safe.new.peer_secret(Safe.new)
[Safe.new].each { |o| p y(o) { |v| v }.send("pu" + "b") }
p y("abc") { |v| v }.send("up" + "case")
