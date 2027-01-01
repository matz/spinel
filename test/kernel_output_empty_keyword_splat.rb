# `**k` with an empty hash adds no argument to a Kernel function, and one that
# holds pairs is its last argument.
def f(*r, **k) = p(*r, **k)
def g(*r, **k) = puts(*r, **k)
def h(*r, **k) = format(*r, **k)
def i(*r, **k) = print(*r, **k)
f
f 1
f 1, "a"
f a: 1
f 2, a: 1
g
g 1, [2, 3]
g a: 1
puts h("%d-%s", 1, "x"), h("%<a>d", a: 3)
i 1, "b\n"
p f(1, 2), f(3)

def note(k)
  puts "a", **k
end
def text(k) = format("%s", 1, **k)
def out(k) = print("x\n", **k)
def only(k) = p(**k)
def line(*r, **k) = printf(*r, **k)
note({})
note({ a: 1 })
puts text({})
out({})
p only({}), only({ b: 1 })
line("%d\n", 3)
p(*[1], **{})
x = p(2, **{})
p x
