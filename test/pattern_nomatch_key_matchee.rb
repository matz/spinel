# A hash pattern that misses a key raises NoMatchingPatternKeyError, whose
# #key is the missing key and #matchee the hash it was looked up in -- the
# innermost one when the pattern nests. Built by hand, the error carries
# what key: and matchee: gave it, and #key / #matchee raise without them.
def t
  yield
  puts "matched"
rescue NoMatchingPatternKeyError => e
  p [e.key, e.matchee, e.message]
end

t { { a: 1 } => { b: } }
t { { x: { a: 1 } } => { x: { b: } } }
t { { "s" => 1, a: 2 } => { a: Integer, s: } }
t do
  case { a: 1, b: 2 }
  in { a: Integer, c: }
  end
end

begin
  [1] => { a: }
rescue NoMatchingPatternError => e
  p [e.class, e.respond_to?(:key), e.respond_to?(:matchee)]
end

begin
  { a: 1 } => { z: }
rescue NoMatchingPatternError => e
  p [e.class, e.respond_to?(:key), e.respond_to?(:matchee)]
  p e.is_a?(NoMatchingPatternKeyError) ? e.key : nil
end

x = NoMatchingPatternKeyError.new("m", matchee: { q: 1 }, key: :q)
p [x.key, x.matchee, x.message]
y = NoMatchingPatternKeyError.new("m")
begin
  y.key
rescue ArgumentError => e
  p e.message
end
begin
  y.matchee
rescue ArgumentError => e
  p e.message
end
