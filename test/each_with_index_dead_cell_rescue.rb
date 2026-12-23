# spinel: gc-stress
# The block form of each_with_index leaves its Enumerator arm out, and with it
# the cell that arm's closure would take for the receiver. A method with a
# setjmp (a rescue, ensure, catch, loop, Mutex#synchronize, or a walk ahead of
# a begin) makes nothing for it either: no closure takes the cell, so a raise
# has nothing to land on. A local a closure does take under a rescue (the
# closure made ahead of the begin, or inside it) keeps its cell, made on
# entry, and reads the value the closure left after the raise.

#: (Array[Float] a) -> Float
def w_rescue(a)
  s = 0.0
  begin
    a.each_with_index { |x, i| s += x * (i + 1) }
    raise ArgumentError, "big" if s > 100.0
  rescue ArgumentError
    s = -1.0
  end
  s
end

#: (Array[Float] a) -> Float
def w_ensure(a)
  s = 0.0
  begin
    a.each_with_index { |x, i| s += x * (i + 1) }
  ensure
    s += 0.5
  end
  s
end

#: (Array[Float] a) -> Float
def w_catch(a)
  s = 0.0
  catch(:done) do
    a.each_with_index { |x, i| s += x * (i + 1); throw :done if i == 1 }
  end
  s
end

#: (Array[Float] a) -> Float
def w_loop(a)
  s = 0.0
  loop do
    a.each_with_index { |x, i| s += x * (i + 1) }
    break
  end
  s
end

LOCK = Mutex.new

#: (Array[Float] a) -> Float
def w_sync(a)
  s = 0.0
  LOCK.synchronize do
    a.each_with_index { |x, i| s += x * (i + 1) }
  end
  s
end

#: (Array[Float] a, String n) -> Float
def w_before(a, n)
  s = 0.0
  a.each_with_index { |x, i| s += x * (i + 1) }
  begin
    s += Integer(n)
  rescue ArgumentError
    s = -s
  end
  s
end

#: (Array[Float] a) -> Float
def kept(a)
  s = 0.0
  add = -> { s += a.sum }
  begin
    add.call
    raise ArgumentError, "again"
  rescue ArgumentError
    add.call
  end
  s
end

#: (Array[Float] a) -> Float
def kept_inside(a)
  s = 0.0
  begin
    add = -> { s += a.sum }
    add.call
    raise ArgumentError, "again"
  rescue ArgumentError
    s += 1.0
  end
  s
end

a = [1.5, 2.5, 4.0]
puts w_rescue(a)
puts w_rescue(a * 10)
puts w_ensure(a)
puts w_catch(a)
puts w_loop(a)
puts w_sync(a)
puts w_before(a, "3")
puts w_before(a, "x")
puts kept(a)
puts kept_inside(a)
