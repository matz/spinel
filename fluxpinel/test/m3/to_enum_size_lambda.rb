o = Object.new
p o.to_enum(:each, [1, 2], &->(x, *rest) { [x, rest] }).size
p o.to_enum(:each, [1, 2], &proc { |x, *rest| [x, rest] }).size
p o.to_enum(:each, [1, 2]) { |x, *rest| [x, rest] }.size
p o.to_enum(:each, 1, 2, &->(a, b) { a + b }).size
p o.to_enum(:each, [3], &->(a) { a }).size
p o.to_enum(:each, [3, 4], &proc { |a, b| [a, b] }).size
begin
  o.to_enum(:each, 1, 2, &->(a) { a }).size
rescue ArgumentError => e
  puts e.message
end
p o.to_enum(:each, &->() { 0 }).size
