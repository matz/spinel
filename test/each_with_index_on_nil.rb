# each_with_index without a block on a value that is nil at run time
def list(on) = on ? [3, 1] : nil
def table(on) = on ? {b: 1} : nil

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

[true, false].each do |on|
  t { list(on).each_with_index.to_a }
  t { list(on).each_with_index.sort_by { |x, i| x } }
  t { list(on).each_with_index.min_by { |x, i| x } }
  t { list(on).each_with_index.max_by { |x, i| x } }
  t { list(on).each_with_index.group_by { |x, i| i } }
  t { list(on).each_with_index.partition { |x, i| x > 1 } }
  t { list(on).each_with_index.find { |x, i| x == 1 } }
  t { list(on).each_with_index.flat_map { |x, i| [x, i] } }
  t { list(on).each_with_index.first }
  t { list(on).each_with_index.next }
  t { list(on).each_with_index.size }
  t { list(on)&.each_with_index&.size }
  t { table(on).each_with_index.sort_by { |x, i| i } }
  t { table(on).each_with_index.first }
end
