# `v&.walk&.each_with_index { }` on a value that may be nil
def list(on) = on ? [3, 1] : nil
def table(on) = on ? {b: 1, a: 2} : nil

[true, false].each do |on|
  p list(on)&.map&.each_with_index { |x, i| [x, i] }
  p list(on)&.select&.each_with_index { |x, i| i > 0 }
  p list(on)&.reject&.each_with_index { |x, i| i > 0 }
  p list(on)&.sort_by&.each_with_index { |x, i| x }
  p list(on)&.filter_map&.each_with_index { |x, i| x if i > 0 }
  p list(on)&.flat_map&.each_with_index { |x, i| [x, i] }
  p list(on)&.min_by&.each_with_index { |x, i| -i }
  p list(on)&.max_by&.each_with_index { |x, i| -i }
  p list(on)&.group_by&.each_with_index { |x, i| i }
  p list(on)&.partition&.each_with_index { |x, i| i > 0 }
  p list(on)&.find_index&.each_with_index { |x, i| x == 1 }
  p list(on)&.each&.each_with_index { |x, i| x }
  p table(on)&.map&.each_with_index { |(k, v), i| [k, v, i] }
  p table(on)&.select&.each_with_index { |(k, v), i| i > 0 }

  p list(on)&.map&.each_with_index { |x, i| break i }
  p list(on)&.sort_by&.each_with_index { |x, i| break i }
  p list(on)&.select&.each_with_index { |x, i| break i }

  p list(on)&.map
  p list(on)&.map&.size
  p list(on)&.map&.with_index(1) { |x, i| x * i }
end
