# send(:Integer, *a, **k) reads exception: from the keywords handed on, as the
# written Integer(*a, **k) does, and a `&b` handed on beside them is not called.
def t
  p yield
rescue ArgumentError, TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def int(*a, **k) = send(:Integer, *a, **k)
def int_all(...) = send(:Integer, ...)
def flo(...) = __send__(:Float, ...)
def rat(*a, **k) = send("Rational", *a, **k)
def com(*a, **k, &b) = send(:Complex, *a, **k, &b)
def pub(...) = public_send(:Integer, ...)
def one(x, **k, &b) = Integer(x, **k, &b)
def lst(*a, **k, &b) = Float(*a, **k, &b)

t { int("12") }
t { int("z", exception: false) }
t { int("11", 2, exception: false) }
t { int("z") }
t { int }
t { int(1, 2, 3) }
t { int("1", foo: 1) }
t { int("1", exception: 3) }
t { int_all("z", exception: false) }
t { int_all("z", 36) }
t { int_all("7") }
t { flo("1.5") }
t { flo("q", exception: false) }
t { flo("q") }
t { rat(1, 3) }
t { rat("q", exception: false) }
t { rat("q", 3, exception: false) }
t { com("1+2i") }
t { com("q", exception: false) { raise } }
t { com(1, 2) }
t { com(*["3"]) }
t { pub("1", exception: false) }
t { one("z", exception: false) { raise } }
t { one("5") }
t { lst("z", exception: false) { raise } }
t { lst("2.5", exception: true) }
k = { exception: false }
l = ["12", 3]
t { send(:Integer, *l, **k) }
t { send(:Integer, *["z"], **k) }

# a public_send of the private method raises with the keywords handed on too; Kernel's own is public
def pub_blk(x, **k, &b) = public_send(:Integer, x, **k, &b)
def pub_kw(x, **k) = public_send(:Float, x, **k)
def pub_kernel(x, **k, &b) = Kernel.public_send(:Integer, x, **k, &b)
t { pub_blk("1", exception: true) { raise } }
t { pub_blk("z", exception: false) }
t { pub_kw("1") }
t { pub_kernel("z", exception: false) { raise } }
t { pub_kernel("12") }

# a block that is not the method's own `&b`: the program around the call compiles
def other_blk(*a, **k, &b)
  c = b
  send(:Rational, *a, **k, &c)
end
p((other_blk("q") rescue :err))
