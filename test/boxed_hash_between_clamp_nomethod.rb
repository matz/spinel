# A Hash is not Comparable: a boxed Hash's between? and clamp raise
# NoMethodError, while its <, <=, > and >= are subset tests.
[{b: 2}, 5, "m", {"k" => 1}, {1 => 2}].each do |x|
  p((x.between?(1, 50) rescue $!.class))
  p((x.clamp(1, 50) rescue $!.class))
  p((x.clamp(1..50) rescue $!.class))
end
h = [{a: 1}, 3][0]
p h <= {a: 1, b: 2}, h > {}, h < {a: 1}
begin
  h.between?({}, {a: 1, b: 2})
rescue NoMethodError => e
  puts e.message
end
p(({b: 2}.between?(1, 50) rescue $!.class))
p(({b: 2}.clamp(1, 50) rescue $!.class))
