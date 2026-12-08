# send and __send__ reach Kernel's private functions the program spells, on self and on any receiver, for a
# name read from a table; public_send raises for them, or reaches method_missing.
class C
  def table = [:puts, :format]
  def run(o)
    names = table
    o.send(names[0], "hi")
    o.__send__(names[0], "hi2")
    send(names[0], "self")
  end
end
class O; end
C.new.run(O.new)
class P
  def table = [:puts, :format]
  def go
    public_send(table[0], "x")
  rescue NoMethodError => e
    puts "NME #{e.message[0, 24]}"
  end
end
P.new.go
class M
  def table = [:puts]
  def method_missing(n, *a) = "mm #{n} #{a}"
  def respond_to_missing?(*) = true
  def go = public_send(table[0], "m")
  def go2 = send(table[0], "s")
end
puts M.new.go
M.new.go2
class R
  def table = [:raise, :puts]
  def run
    names = table
    send(names[0], "boom")
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
R.new.run
class Q
  def table = [:puts]
  def go(o)
    o.public_send(table[0], "q")
  rescue NoMethodError => e
    puts "NME #{e.message[0, 24]}"
  end
end
Q.new.go(O.new)
class Blank < BasicObject
  def table = [:puts]
  def run = __send__(table[0], "hello")
  def method_missing(n, *a) = "mm #{n}"
end
::Kernel.p Blank.new.run
class KB < BasicObject
  include ::Kernel
  def table = [:puts]
  def run = __send__(table[0], "hello")
  def method_missing(n, *a) = "mm #{n}"
end
::Kernel.p KB.new.run
