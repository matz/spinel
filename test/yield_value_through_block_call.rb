# A yield inside a block calls the same method's block: a value it reaches
# that way has every call site's kind, not the first one's.
def through_then(n, &b)
  return through_then(n - 1, &b) if n > 0
  1.then { yield }
end
p through_then(2) { "s" }, through_then(1) { 3 }

def through_local(n, &b)
  return through_local(n - 1, &b) if n > 0
  x = 1.then { yield }
  x
end
p through_local(2) { "s" }, through_local(1) { 3 }

def through_map(n, &b)
  return through_map(n - 1, &b) if n > 0
  [3, 4].map { |x| yield x }
end
p through_map(2) { |x| x + 1 }, through_map(1) { |x| x.to_s }

def loop_break
  loop { break yield }
end
p loop_break { [1] }, loop_break { "z" }, loop_break { nil }

def loop_break_call(&b)
  loop { break b.call }
end
p loop_break_call { [1] }, loop_break_call { "z" }

def thrown
  catch(:t) { throw :t, yield }
end
p thrown { [1] }, thrown { "z" }

def caught(&b)
  catch(:t) { b.call }
end
p caught { [1] }, caught { "z" }, caught { 2 }

# a site whose block answers through another such method
def outer(n, &b)
  return outer(n - 1, &b) if n > 0
  1.then { yield }
end
p outer(1) { through_then(1) { nil } }, outer(1) { through_then(1) { 2.5 } }

# lowered for the yield in its Thread or Fiber
def threaded
  Thread.new { yield }.join
  1.then { yield }
end
p threaded { "s" }, threaded { 3 }

def fibered
  Fiber.new { yield }.resume
  1.then { yield }
end
p fibered { "s" }, fibered { nil }

# a block that answers through such a method by `next`
p outer(1) { |q| next through_then(1) { nil } if q.nil?; 4 }
