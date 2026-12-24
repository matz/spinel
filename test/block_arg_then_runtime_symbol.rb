# A block argument made by then's block: its answer, from its last value
# or a next, may be a Symbol made at run time.
begin
  p [1, 2, 3].sum(&"f".then { |s| next "s" if ARGV.size < 99; ("to_" + s).to_sym })
rescue TypeError => e
  p e.message
end
p [1, 2].map(&:x.then { |s| next :to_s if ARGV.size < 99; s })
p [1, 2].map(&"s".yield_self { |s| ("to_" + s).to_sym })
p %w[a b].map(&1.then { |n| n > 0 ? :upcase : :downcase })
p [1, 2, 3].sum(&"f".then { |s| next "s" if ARGV.size > 99; ("to_" + s).to_sym })
