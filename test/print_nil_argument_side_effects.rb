$log = []
def n(tag) = ($log << tag; nil)
def t(tag) = ($log << tag; true)
def f(tag) = ($log << tag; false)

def foo
  puts "side effect"
  nil
end
print(foo)
print(nil.tap { puts "tap" })

print(n(1)); print n(2); Kernel.print(n(3)); print(*[n(4)])
print(if t(5) then n(6) end); print(while f(7); end)
print(n(8) || n(9)); print(n(10) && n(11))
print(begin; n(12); end); print((n(13); n(14)))
print(case n(15) when nil then n(16) end)
v = print(n(17)); p v
[1].each { print n(18) }
def m = print(n(19))
m
print(n(20)) if true
print(nil)
puts
p $log
