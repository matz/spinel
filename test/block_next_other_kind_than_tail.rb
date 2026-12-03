# A block whose `next` value and tail are of different kinds (a String,
# Float or Integer beside an Array, an empty `[]` or `{}` beside a number)
# answers a boxed value: then, sort_by, instance_exec, map, transform_values.
r = 1.then do |n|
  next "s" if ARGV.size > 99
  [n]
end
p r
p 1.then { |n| next "s" if n > 5; [n] }
p 9.then { |n| next "s" if n > 5; [n] }
p 9.then { |n| next 1.5 if n > 5; [n] }
p "abcdefg".then { |n| next 1 if n.size > 5; [n] }
p 9.then { |n| next "s" if n > 5; [n, "t"] }
p 1.then { |n| if n > 5 then next "s" end; a = [n]; a }
p [3, 1].sort_by { |n| next "s" if n > 5; [n] }
p [3, 9].sort_by { |n| next "s" if n > 99; [n] }
p [3, 1, 2].sort_by { |n| next 1.5 if n == 2; n }
p %w[b a].sort_by { |s| next 1 if s.size > 5; s }
p 1.instance_exec(2) { |n| next "s" if n > 5; [n] }
p 1.instance_exec(9) { |n| next "s" if n > 5; [n] }
p [0, 1].map { |v| next [] if v.zero?; v }
p [0, 1].map { |v| next({}) if v.zero?; v }
p [0, 1].map { |v| next [] if v.zero?; [v] }
p({a: 0, b: 1}.transform_values { |v| next [] if v.zero? })
h = {"a" => 0, "b" => 1}
p h.transform_values { |v| next [] if v.zero?; v }
p h.transform_values { |v| next({}) if v.zero?; v * 2 }
