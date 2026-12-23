# spinel: reject-unsupported: unsupported call
# a method that makes a block passes on its own: the block would run in the method's `$~`, not its caller's
def run(&b) = b.call
def m(&b)
  k = proc { 1 }
  run(&b)
end
m { 1 }
p proc { 1 }.binding.eval("proc { |v| $~ = v }")
