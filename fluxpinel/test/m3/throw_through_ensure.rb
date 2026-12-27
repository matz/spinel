# what an ensure clause does while a throw passes through it: catch, throw, rescue, return, other threads
# part 1
catch(:x) { begin; throw :x; ensure; Thread.handle_interrupt(Object => :never) { }; puts "printed"; end }
p catch(:x) { begin; throw :x, 3; ensure; Thread.handle_interrupt(Object => :never) { p :in }; puts "after"; end }
# part 2
r = catch(:x) do
  begin
    throw :x, 4
  ensure
    begin
      begin
        raise "inner"
      ensure
        p :i
      end
    rescue => e
      p e.message
    end
  end
end
p r
r = catch(:x) do
  begin
    begin
      throw :x, 5
    ensure
      begin; raise IOError, "one"; rescue IOError; p :rescued; end
    end
  ensure
    begin; raise "two"; rescue; p :rescued2; end
  end
end
p r
# part 3
p catch(:y) { begin; throw :y, 7; ensure; p(catch(:z) { begin; throw :z, 8; ensure; p 9; end }); p :after; end }
# part 4
def m
  yield
ensure
  p :m
end
p catch(:a) { begin; throw :a, 1; ensure; p(catch(:b) { throw :b, 2 }); p :x; end }
p catch(:a) { begin; throw :a, 1; ensure; [1, 2].each { |i| break }; p :y; end }
p catch(:a) { begin; throw :a, 1; ensure; m { p :z }; p :w; end }
p catch(:a) { begin; throw :a, 1; ensure; Fiber.new { p :f }.resume; p :v; end }
p catch(:a) { begin; throw :a, 1; ensure; Thread.new { p catch(:q) { throw :q, 5 } }.join; p :u; end }
p catch(:a) { begin; throw :a, 1; ensure; (Integer("x") rescue p(:r)); p :t; end }
p (begin; raise "e"; rescue; catch(:a) { begin; throw :a, 1; ensure; p $!; end }; end)
p catch(:a) { begin; throw :a, 1; ensure; p $!; end }
def ret = catch(:a) { begin; throw :a, 1; ensure; return 9; end }
p ret
p [1, 2].map { |i| catch(:a) { begin; throw :a, i; ensure; next 7; end } }
p catch(:a) { begin; throw :a, 1; ensure; catch(:c) { begin; throw :a, 2; ensure; p :n; end }; p :never; end }
# part 5
def log(*a) = print(a.inspect, " ")
def nest(n)
  catch(:"t#{n}") do
    begin
      throw :"t#{n}", n
    ensure
      log(n, n > 0 ? nest(n - 1) : :end)
    end
  end
end
p nest(6)
p catch(:o) { catch(:i) { begin; throw :o, 1; ensure; begin; throw :i, 2; ensure; log(:x); end; end }; log(:here); 3 }
p catch(:o) { [1, 2, 3].each { |i| begin; throw :o, i; ensure; log([4, 5].map { |j| next j * 2 if j == 4; j }); end } }
p catch(:o) { begin; begin; throw :o, 1; ensure; raise "x"; end; rescue => e; log(e.message); 2; end }
p catch(:o) { begin; throw :o, 1; ensure; log(catch(:o) { throw :o, 9 }); end }
def y = yield
p catch(:o) { y { begin; throw :o, 1; ensure; y { log(:b) }; end } }
q = Queue.new
t = Thread.new { catch(:o) { begin; throw :o, 1; ensure; q.pop; log(:popped); end } }
u = Thread.new { catch(:u) { begin; throw :u, 2; ensure; q << 1; sleep 0.01; log(:slept); end } }
p t.value, u.value
p catch(:o) { begin; throw :o, 1; ensure; GC.start; log("s" * 3); end }
e = Enumerator.new { |z| z << 1; z << 2 }
p catch(:o) { begin; throw :o, 1; ensure; log(e.next, e.next); end }
p (begin; catch(:o) { begin; throw :o, 1; ensure; throw :nope; end }; rescue UncaughtThrowError => x; x.message; end)
def brk = [1].each { |i| begin; throw :o, 1; ensure; break 5; end }
p catch(:o) { [brk, 6] }
while true
  catch(:w) { begin; throw :w; ensure; log(:w); end }
  break
end
puts
