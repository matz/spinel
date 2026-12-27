# A Kernel function called with a splat and the method's own block
def r(*a, &b) = raise(*a, &b)
def e(*a, &b) = exit(*a, &b)
def s(*a, &b) = sleep(*a, &b)
def th(*a, &b) = throw(*a, &b)
def t(n)
  yield
rescue Exception => e
  p n, e.class, e.message
end
t(1) { r(ArgumentError, "own") }
t(2) { r("x") { 1 } }
t(3) { e(3) { 2 } }
t(4) { p s(0) }
t(5) { p(catch(:k) { th(:k, 5) }) }
t(6) { e(1, 2) }
def i(*a, &b) = Integer(*a, &b)
def f(*a, &b) = Float(*a, &b)
def rn(*a, &b) = Kernel.rand(*a, &b)
def st(*a, &b) = String(*a, &b)
def ar(*a, &b) = Array(*a, &b)
def l(*a, &b) = loop(*a, &b)
def kl(*a, &b) = Kernel.loop(*a, &b)
def ps(*a, &b) = p(*a, &b)
t(11) { p i("ff", 16) { } }
t(12) { p i("12"), i("x") }
t(13) { p i("12", exception: false), i("x", exception: false) }
t(14) { p f("1.5"), rn(1), st(3), ar(nil), ar([1]) }
n = 0
t(15) { p(l { n += 1; break n if n > 3 }) }
t(16) { p(kl { raise StopIteration, "z" }) }
t(17) { l(1) { break } }
t(20) { i }
t(21) { p ps(1, 2) { } }
t(31) { loop(1) { break } }
t(32) { a = [1]; loop(*a) { break } }
t(33) { a = []; p(loop(*a) { break 4 }) }
p l.class, l.size
