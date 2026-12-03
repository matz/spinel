# A two-parameter block over an Enumerator held in a local that may be nil
# (the `nil` write never runs): the element and the index are bound boxed,
# and a push into the first parameter is a String's `<<`, not an Array's.

u = +"w"
e = [u].lazy.with_index
e = nil if ARGV.size > 99
p e.map { |x, i| x << i.to_s }.to_a

e2 = [+"a", +"b"].lazy.each_with_index
e2 = nil if ARGV.size > 99
p e2.select { |x, i| x << i.to_s; i > 0 }.to_a

e3 = [+"c", +"d"].lazy.with_index(1)
e3 = nil if ARGV.size > 99
p e3.filter_map { |x, i| x << i.to_s if i > 1 }.to_a

e4 = [+"e", +"f"].lazy.with_index
e4 = nil if ARGV.size > 99
p e4.take(1).map { |x, i| x << i.to_s }.to_a

e5 = [+"g", +"h"].each_with_index
e5 = nil if ARGV.size > 99
p e5.map { |x, i| x << i.to_s }

e6 = [+"k"].each.with_index
e6 = nil if ARGV.size > 99
p e6.reject { |x, i| x << i.to_s; false }

e7 = [[1], [2]].each_with_index
e7 = nil if ARGV.size > 99
p e7.map { |x, i| x << i }
