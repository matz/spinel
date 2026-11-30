# An Enumerable call (count, map) on a block parameter that holds nil and
# is also written an Enumerator raises nil's NoMethodError for the call.
[nil].each do |v|
  v = [1].each if ARGV.size > 99
  begin
    p v.count
  rescue NoMethodError => e
    p e.message
  end
  begin
    p v.map { |x| x }
  rescue NoMethodError => e
    p e.message
  end
end
[[1, 2].each].each do |v|
  v = nil if ARGV.size > 99
  p v.count, v.map { |x| x * 2 }
end
