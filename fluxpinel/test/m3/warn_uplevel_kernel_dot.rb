$stderr = $stdout
def inner = Kernel.warn("k1", uplevel: 1)
def outer
  inner
end
outer
def inner2 = warn("w1", uplevel: 1)
def outer2
  inner2
end
outer2
eval("warn('z', uplevel: 0)", nil, "zero.rb", 0)
eval("Kernel.warn('z2', uplevel: 0)", nil, "zero.rb", 0)
eval("warn('z3', uplevel: 0)", nil, "one.rb", 1)
