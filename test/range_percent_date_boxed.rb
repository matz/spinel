# Range#% on a boxed Range: a Range of Dates steps by its begin's own `+ n`,
# as its step(n) does; an Integer and a Float Range as before
require "date"
r = Date.new(2024, 1, 1)..Date.new(2024, 1, 10)
p (r % 3).map(&:day)
p ((1..10) % 3).to_a
p ((1.0..2.0) % 0.5).to_a
