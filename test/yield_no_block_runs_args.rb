# A yield with no block runs its arguments before it raises LocalJumpError,
# as CRuby does: `yield(1 / x)` raises ZeroDivisionError, and an argument's
# output is printed. The raise used to stand in for the whole yield, and the
# arguments never ran.
def arg(s)
  puts "arg #{s.inspect}"
  s
end

def statement
  yield(arg(1), arg(2))
  puts "not reached"
end

def value(x)
  v = yield(1 / x)
  v + 1
end

def tail
  yield(arg("tail"))
end

def splat
  yield(*arg([3, 4]))
end

def setup_lines
  yield("<#{arg(5)}>", {a: arg(6)}, [arg(7)].map { |z| z + 1 })
end

def guarded
  yield(arg(8)) if block_given?
  puts "guarded"
end

def both(x)
  r = yield(arg(x))
  puts r.inspect
end

def try
  yield
rescue LocalJumpError => e
  puts "LocalJumpError: #{e.message}"
rescue ZeroDivisionError => e
  puts "ZeroDivisionError: #{e.message}"
end

try { statement }
try { value(0) }
try { value(2) }
try { tail }
try { splat }
try { setup_lines }
guarded
both(9) { |y| y * 2 }
try { both(10) }
