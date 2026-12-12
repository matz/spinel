# `t.__send__(m, *args)` of a Kernel output function on a receiver that may
# be an instance of a class defining its own puts, print or p: the others
# run Kernel's function, which writes to $stdout (an IO receiver its own).
class Sub
  def puts(*a) = Kernel.puts("Sub#puts#{a.inspect}")
  def print(*a) = Kernel.puts("Sub#print#{a.inspect}")
  def p(*a) = Kernel.puts("Sub#p#{a.inspect}") || :sub
end
class Plain; end
class Writer
  def write(*s) = Kernel.puts("Writer#write#{s.inspect}")
end
def via(t, m, *args) = t.__send__(m, *args)
def pub(t, m, *args) = t.public_send(m, *args)
n = ARGV.size + 4
list = (1..n).map { |i| "e#{i}" }
[Sub.new, Plain.new, Writer.new].each do |t|
  via(t, :puts, "a", "b")
  via(t, :puts, *list)
  via(t, :print, "x", "y", "\n")
  via(t, :puts)
  r = via(t, :p, 1, [2])
  Kernel.puts r.inspect
end
via($stdout, :puts, "io", "out")
via($stdout, :print, "io-print\n")
Kernel.puts((pub(Plain.new, :puts, "x") rescue $!.class).inspect)
Kernel.puts pub(Sub.new, :puts, "pub").inspect
# print through IO writes $\ after the list
$\ = "!\n"
via($stdout, :print, *list)
via(Plain.new, :print, *list)
$\ = nil
