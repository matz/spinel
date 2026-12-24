# to_proc on a value a yielding method hands back, which may be a Symbol
# made at run time: the Symbol's proc.
def y(v) = yield(v)

y("emi") { |v| v } if ARGV.size > 99
up = y("upcase".to_sym) { |v| v }
p up.to_proc.call("ab")
down = y(:downcase) { |v| v }
p down.to_proc.call("XY")
p %w[a b].map(&up)
pr = y(proc { |s| s * 2 }) { |v| v }
p pr.to_proc.call("q")
