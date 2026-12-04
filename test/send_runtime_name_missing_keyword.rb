# A send by a run-time name to a method with a required keyword the
# positional arguments cannot supply raises CRuby's missing keyword.
class P
  def req(a, b:) = a
  def req0(b:) = b
  def req2(a, c, b:, d:, e: 5) = a
  def rest(*a, k:) = a
  def opt(a = 1, b = 2, b2 = 3) = [a, b, b2]
end
def snd0(o, m) = o.__send__(m)
def snd1(o, m, x) = o.__send__(m, x)
def snd2(o, m, x, y) = o.__send__(m, x, y)
def pub1(o, m, x) = o.public_send(m, x)
def pub0(o, m) = o.public_send(m)
def try
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
o = P.new
try { snd0(o, :opt) }
try { snd1(o, :opt, 4) }
try { snd2(o, :opt, 4, 5) }
try { snd1(o, :req, 1) }
try { snd0(o, :req0) }
try { snd2(o, :req2, 1, 2) }
try { snd1(o, :rest, 1) }
try { snd0(o, :rest) }
try { pub1(o, :req, 1) }
try { pub0(o, :req0) }
try { snd0(o, :req) }
try { snd2(o, :req, 1, 2) }
try { snd1(o, :req2, 1) }
try { snd1(o, :req0, 1) }

# a subclass's inherited method, another class's method of the name, and
# a send that passes the keyword
class Q < P; end
class R
  def req(a) = [:r, a]
end
def sk(o, m, x) = o.__send__(m, x, b: 3)
try { snd1(Q.new, :req, 1) }
try { snd1(R.new, :req, 1) }
try { sk(P.new, :req, 1) }

# keywords spread from a Hash, and from an empty one
class Calc
  def kw(a, k: 1, j: 2) = "kw #{a} #{k} #{j}"
  def reqkw(a, k:) = "reqkw #{a} #{k}"
end
c = Calc.new
opts = { k: 4 }
try { c.send("k" + "w", 0, **opts) }
try { c.send("req" + "kw", 0, **opts) }
try { c.send("req" + "kw", 0, k: 6) }
try { c.send("req" + "kw", 0, **{}) }
