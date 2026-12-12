# a String logical value boxed: handle on the left, jumps on the right
def lv(s, t) = [s || t, 1]
p lv(+"a", +"b")
p lv(nil, +"b")
def lv2(s, t) = [(s && t), 1]
p lv2(+"a", +"b")
p lv2(nil, +"b")
def lv3(s)
  [(p 1; s || "d"), 2]
end
p lv3(+"x")
p lv3(nil)
def ret_r(s)
  [s || (return :none), 3]
end
p ret_r(+"y")
p ret_r(nil)
r = [1, 2].map do |i|
  s = i == 1 ? +"m" : nil
  [s || (next :skip), i]
end
p r
r2 = [1, 2].each do |i|
  s = i == 2 ? +"b" : nil
  x = [s || (break :brk), i]
  p x
end
p r2
q = +"keep"
arr = [q || "no", 1]
arr[0] << "!"
p q
f = Fiber.new do
  s = +"fib"
  Fiber.yield 1
  s || "zz"
end
p f.resume
fr = f.resume
p fr
fr << "?"
p fr
f2 = Fiber.new { (t = +"tt"; t) || 5 }
p f2.resume
