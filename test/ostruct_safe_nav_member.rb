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
# The nil test of a `&.` is no call to a member named `nil?`.
t = OpenStruct.new(nil?: true)
p t&.class, t&.nil?, t.nil?
# A boxed value of another class has the methods an OpenStruct is refused.
y = [OpenStruct.new(instance_variables: :member, methods: 1, tap: 2), Object.new, 5]
p y[0]&.instance_variables, y[0].instance_variables, y[0]&.methods, y[0]&.tap
p y[1]&.instance_variables, y[1].instance_variables, y[1]&.methods.class, y[2].methods.class
# The operand of `&expr` is evaluated once, and checked, also where the member answers.
i = 0
g = -> { i += 1; proc { |k, v| p [k, v] } }
nb = -> { i += 1; nil }
p o&.each_pair(&nb.call), o.each_pair(&nb.call), o&.each_pair(&g.call), i
p q&.each_pair(&g.call).class, q.each_pair(&g.call).class, n&.each_pair(&g.call), i
begin; o&.each_pair(&1); rescue TypeError => e; puts e.message; end
begin; o.each_pair(&1); rescue TypeError => e; puts e.message; end
