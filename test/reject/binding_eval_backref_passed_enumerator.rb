# spinel: reject-unsupported: unsupported call
# a method that makes a block passes its own on to an enumerator
def m(&b)
  k = proc { 1 }
  [1, 2].each_with_index.select(&b)
end
m { 1 }
p proc { 1 }.binding.eval("proc { |v| $~ = v }")
