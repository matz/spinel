# A prepended forward ahead of an empty initialize on Hash checks a `**h`'s
# keys as it binds, raising ArgumentError inside both rescue modifiers and
# begin/rescue expressions.
module E; def initialize(*) = nil; end
module A; def initialize(*a, capacity: 1) = super; end
Hash.prepend(E); Hash.prepend(A)
h = { bar: 1 }
p((Hash.new(**h) rescue $!.message))
x = begin
  Hash.new(**h)
rescue ArgumentError => e
  e.message
end
p x
