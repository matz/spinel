# A release build's ZeroDivisionError and Hash#fetch's KeyError name the
# builtin method that raised them, at the line that called it, as CRuby's
# first backtrace line reads.
def first_frame
  yield
  puts "no raise"
rescue ZeroDivisionError, KeyError => e
  puts e.backtrace.first
end

def divide(a, b) = a / b

zero = ARGV.size
x = 7
first_frame { divide(1, zero) }
first_frame { 5 % zero }
first_frame { x /= zero }
first_frame { x %= zero }
first_frame { 5.div(zero) }
first_frame { 5.modulo(zero) }
first_frame { 5.divmod(zero) }
first_frame { [1, 2].map { |v| v / zero } }
first_frame { 8 / 2 }
first_frame { {a: 1}.fetch(:b) }
first_frame { {"a" => 1}.fetch("b") }
h = {}
first_frame { h.fetch(1) }
