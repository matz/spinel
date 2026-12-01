# Prime's class-level each through a Class value held in a variable, as
# ruby/spec's library/prime calls it (`@object = Prime; @object.each`).
require "prime"

@object = Prime
p @object.each(10) { |x| x }
p @object.each(10) { |x| break x }
r = []
@object.each(30) { |x| r << x }
p r
r = []
@object.each { |x| break if x > 12; r << x }
p r
p @object.each(7).to_a
p Prime.first(5)
