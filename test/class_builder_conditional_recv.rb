# A class builder called on a condition that picks the builtin, or on a
# write of one, makes its class as a call on a local holding it does.
p (nil; unless ARGV.any? then Data end).define(:a, :b).new(a: 1, b: 2).b
p (ARGV.any? ? nil : Data).define(:a).new(a: 5).a
p((t = (ARGV.any? ? nil : Data)).define(:a).new(a: 7).a)
p t
S = (ARGV.any? ? nil : Struct).new(:x)
p S.new(3).x
begin
  (ARGV.empty? ? nil : Data).define(:a)
rescue NoMethodError => e
  puts e.message
end
