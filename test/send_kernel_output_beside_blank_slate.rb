# A send of puts or print on a boxed receiver, in a program with a class
# below BasicObject: an instance of it has no Kernel and raises
# NoMethodError, every other receiver runs Kernel's function or, for an
# IO, IO's own, also beside a program class's own method of the name.
class Blank < BasicObject; end
class Sub
  def puts(*a) = ::Kernel.puts("Sub#puts#{a.inspect}")
end
class Plain; end
def via(t, m, *args) = t.__send__(m, *args)
n = ARGV.size + 4
list = (1..n).map { |i| "e#{i}" }
[Sub.new, Plain.new, $stdout].each do |t|
  via(t, :puts, "a", "b")
  via(t, :puts, *list)
  via(t, :print, "x", "\n")
end
[["a"], list].each do |args|
  Kernel.puts((via(Blank.new, :puts, *args) rescue $!.class).inspect)
  Kernel.puts((via(Blank.new, :print, *args) rescue $!.class).inspect)
end
