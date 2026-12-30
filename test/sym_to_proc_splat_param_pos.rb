# A Symbol passed through a splat or forwarding arguments (...) into a
# required parameter after index 0 reaches to_proc alongside a lambda caller.

def convert_second(x, fn)
  fn.to_proc.call(x)
end

def convert_third(a, b, fn)
  fn.to_proc.call(a + b)
end

def forward_convert(...)
  convert_second(...)
end

def map_second(arr, fn)
  arr.map(&fn)
end

p convert_second(10, ->(v) { v + 2 })
args2 = [41, :succ]
p convert_second(*args2)
p forward_convert(99, :succ)

p convert_third(1, 2, ->(v) { v * 10 })
tail = [20, :succ]
p convert_third(10, *tail)

p map_second([1, 2], ->(v) { v + 5 })
margs = [[1, 2], :succ]
p map_second(*margs)
