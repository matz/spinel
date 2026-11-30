# signo and signm of a SignalException or Interrupt held in a boxed slot;
# any other value raises NoMethodError for the name.
s = SignalException.new("TERM")
s = "x" if ARGV.size > 99
p s.message
p s.signo
p s.signm
i = Interrupt.new
i = 3 if ARGV.size > 99
p i.signo, i.signm
x = ["x", 1][ARGV.size]
begin
  p x.signo
rescue NoMethodError => e
  p e.name
end
