# A tap of a call that never returns (its method ends in a throw) as one
# arm of an if whose other arm is a String, an Integer or an Array: the
# tap's value is never reached, and the if keeps the other arm's type.
def stop = throw(:done)

r = catch(:done) { if ARGV.size < 100 then stop.tap { |x| p x } else "s" end }
p r
r = catch(:done) { if ARGV.size < 100 then stop.tap { |x| p x } else 5 end }
p r
r = catch(:done) { if ARGV.size < 100 then stop.tap { |x| p x } else [1] end }
p r
r = catch(:done) { if ARGV.size > 100 then stop.tap { |x| p x } else "s" end }
p r
r = catch(:done) { ARGV.size > 100 ? 7 : stop.tap { |x| p x } }
p r
puts "ok"
