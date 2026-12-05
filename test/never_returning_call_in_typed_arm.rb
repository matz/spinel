# A call of a method that never returns (throw, exit, an include or a
# prepend in an instance method) as a conditional's arm beside a value of
# another type, or as a block's value on a boxed receiver.
def stop = throw(:done)

x = catch(:done) { ARGV.size > 99 ? 1 : stop }
p x
y = catch(:done) { if ARGV.size > 99 then 1 else stop end }
p y
p(catch(:done) { ARGV.size > 99 ? :sym : stop })
p(catch(:done) { ARGV.size > 99 ? [1] : stop })
p(catch(:done) { ARGV.size > 99 ? 1.5 : stop })
p(catch(:done) { ARGV.size > 0 ? 1 : 2 })

class Host
  def stop = throw(:done)
  def pre = prepend(Comparable)
  def inc = include(Comparable)
end

begin
  z = ARGV.size > 99 ? 1 : Host.new.pre
  p z
rescue NoMethodError => e
  p e.class
end
begin
  z = ARGV.size > 99 ? :s : Host.new.inc
  p z
rescue NoMethodError => e
  p e.class
end

def attempt = catch(:done) { p yield }
attempt { :sym }
attempt { [Host.new, "x"][0].stop }

def t = yield
t { 1 }
p(catch(:done) { t { [Host.new, "x"][0].stop } })

def bye = exit(0)
w = ARGV.size > 99 ? 1 : bye
p w
