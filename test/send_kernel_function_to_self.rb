# `self.send(:puts, a)`: a send of one of Kernel's private functions to a written self
self.send(:puts, "main")
self.__send__(:print, "a", "\n")
p self.send(:format, "%d", 3)
begin
  self.send(:raise, KeyError, "k")
rescue KeyError => e
  p e.message
end

class C
  def go = self.send(:puts, "z")
  def named = self.send("puts", "s")
  def safe = self&.send(:puts, "safe")
  def splat(*a) = self.send(:puts, *a)
  def late(n, *a) = self.send(n, *a)
  def fails = self.send(:fail, ArgumentError, "f")
  def rand0 = self.send(:rand, 1)
  def made = self.send(:lambda) { 3 }.call
  def caught = self.send(:catch, :a) { throw :a, 4 }
  def refused = self.public_send(:puts, "never")
end
x = C.new
x.go
x.named
x.safe
x.splat("a", "b")
x.late(:puts, "late")
p x.rand0, x.made, x.caught
begin
  x.fails
rescue ArgumentError => e
  p e.message
end
begin
  x.refused
rescue NoMethodError
  puts "refused"
end

module M
  def self.go = self.send(:puts, "module")
end
M.go

def on(x) = x.instance_eval { self.send(:puts, "on"); self.send(:format, "%s", self) }
p on(3), on("s")
