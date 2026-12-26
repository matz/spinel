# An exception class that undefines method_missing raises NoMethodError with the
# name of the call, and so do the classes below it.
class Hooked < StandardError
  def method_missing(n, *a) = [:hooked, n, a]
end
class Off < Hooked
  undef method_missing
end
class Below < Off; end
class Later < Hooked; end

def ask(e) = (e.zork(2) rescue [$!.class, $!.name, $!.args])

[Hooked, Off, Below].each do |c|
  raise c, "m"
rescue => e
  p ask(e), (e.foo rescue $!.message)
end

begin
  raise Below, "m"
rescue Hooked => e
  p((e.foo rescue $!.name), (e.name rescue $!.name))
end

class Later
  undef_method :method_missing
end
begin
  raise Later, "m"
rescue => e
  p ask(e)
end

module Without
  def method_missing(n, *a) = [:without, n]
  undef method_missing
end
class Mixed < Hooked
  include Without
end
begin
  raise Mixed, "m"
rescue => e
  p ask(e)
end
