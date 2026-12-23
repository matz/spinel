def t(on)
  p(on ? (yield) : nil)
end
def u = yield
m = ARGV.size > 3 ? nil : 4
t(true) { m += 1 }
p(u { m *= 3 })
r = u { m -= 5 }
p r
f = ARGV.size > 3 ? nil : 1.5
t(true) { f += 1.0 }
$g = ARGV.size > 3 ? nil : 10
t(true) { $g -= 1 }
class K
  def initialize = @v = (ARGV.size > 3 ? nil : 7)
  def go = (yield)
  def run = go { @v += 1 }
end
p K.new.run
n = nil
begin
  t(true) { n += 1 }
rescue NoMethodError => e
  puts "NoMethodError"
end
n = 2 if ARGV.size > 3
p [m, f, $g]
