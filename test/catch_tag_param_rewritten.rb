# The block parameter of an argumentless catch, which the body may also
# write another kind of value to.
p(catch { |o| o = ->(v) { v } if ARGV.size > 99; catch(o) { throw o, :inner2 } })
p(catch { |o| o = 5 if ARGV.size > 99; throw o, :outer })
p(catch { |o| o = :sym if ARGV.empty?; catch(o) { throw :sym, :by_symbol } })
r = catch do |o|
  t = o
  o = "other" if ARGV.empty?
  catch(o) { throw t, :first_tag }
end
p r
p(catch { |o| o = [o] if ARGV.empty?; o.size })
