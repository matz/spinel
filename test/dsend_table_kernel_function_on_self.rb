# A send on self whose name is read out of a table the program builds (a method's answer, a
# Hash from a method) reaches Kernel's private functions it spells, as a literal name's send does.
class C
  def table = [:puts]
  def run
    names = table
    send(names[0], "hello")
  end
end
C.new.run
class D
  def helpers = [:puts, :helper]
  def helper(x) = puts("helper #{x}")
  def go
    helpers.each { |n| send(n, "x") }
    h = { a: :print, b: :format }
    t = pick(h)
    send(t[:a], "p\n")
    puts send(t[:b], "%d", 3)
  end
  def pick(h) = h
end
D.new.go
