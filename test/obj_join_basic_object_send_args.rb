# A literal send or public_send on a boxed value that may be a blank slate
# raises NoMethodError for the send when the blank slate has no Kernel. The
# send's arguments run first, and the exception carries them as CRuby's
# send passes them: the method's name, then its arguments (#args).
class Gauge < BasicObject; end

class Volt < Gauge
  def peak(n) = n
end
v = [Volt.new, 5][ARGV.size]
begin
  v.public_send(:peak, 9)
rescue ::NoMethodError => e
  p e.name, e.args
end

class Amp < Gauge
  def peak = 1
end
a = [Amp.new, 5][ARGV.size]
begin
  a.send(:peak)
rescue ::NoMethodError => e
  p e.name, e.args
end

# a block call in statement position takes the block dispatch: its argument
# still runs before the raise, and the method and the block do not
class Walker < Gauge
  def walk(n) = yield(n)
end
class Runner < Gauge
  def walk(n) = yield(n + 1)
end
w = [Walker.new, Runner.new][ARGV.size]
begin
  w.send(:walk, $stdout.puts("arg")) { |i| p i }
rescue ::NoMethodError => e
  p e.name, e.args
end

# an Object method the blank slate lacks, called directly
class Ohm < Gauge; end
o = [Ohm.new, 5][ARGV.size]
begin
  o.inspect
rescue ::NoMethodError => e
  p e.name, e.args
end

# a send named by a String passes the name on as written, the frozen literal
begin
  v.public_send("peak", 9)
rescue ::NoMethodError => e
  p e.name, e.args, e.args[0].frozen?
end
begin
  w.send("walk", 1) { |i| p i }
rescue ::NoMethodError => e
  p e.name, e.args
end
