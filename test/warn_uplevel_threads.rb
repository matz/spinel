# warn(..., uplevel: 2) in two threads: the thread parks inside a(), which
# records its frame, while the main thread warns through b(); each warn
# prints the location of its own thread's call.
def m(tag) = warn("m #{tag}", uplevel: 2)
def a(q, tag)
  q.pop
  m(tag)
end
def b(tag)
  m(tag)
end
q = Queue.new
t = Thread.new { a(q, "thread") }
Thread.pass until t.status == "sleep"
b("main")
q << 1
t.join
puts "done"
