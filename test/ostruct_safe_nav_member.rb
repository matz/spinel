# `os&.name` where a member is named like a method of OpenStruct answers the
# member, as `os.name` does, and nil on nil.
require "ostruct"
o = OpenStruct.new(each_pair: 1, to_h: 2, class: 3)
p o&.each_pair { |k| raise "ran" }
p o&.to_h { |k| raise "ran" }
p o&.each_pair, o&.to_h, o&.class
x = [o, nil, 7]
p x[0]&.each_pair, x[1]&.each_pair, x[0]&.to_h, x[1]&.to_h, x[2]&.class, x[1]&.class
q = OpenStruct.new(z: 1)
p q&.to_h, q&.class, (q&.each_pair { |k, v| p [k, v] })
n = ARGV.empty? ? nil : q
p n&.each_pair { |k, v| p k }, n&.to_h { |k, v| [v, k] }
c = 0
mk = -> { c += 1; o }
p mk.call&.to_h, c
