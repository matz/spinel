# Symbol has [], =~, match and size of String's methods, but no count, index, tr, sub or gsub.
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def name = :abc
sym = :hello
try { :abc.count("a") }
try { sym.index("l") }
try { sym.index(/l/) }
try { name.sub("a", "b") }
try { sym.gsub("l", "L") }
try { sym.gsub(/l/) { |m| m.upcase } }
try { [:a, :b].map { |x| x.tr("a", "b") } }
try { sym&.index("l") }

# through to_s, and the ones Symbol has
p sym.to_s.gsub("l", "L"), sym.name.index("l")
p sym[1], sym[1..2], sym =~ /l/, sym.match?(/l/), sym.start_with?("h"), sym.end_with?("o"), sym <=> :a, sym.size
