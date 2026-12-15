# String#grapheme_clusters and #each_grapheme_cluster segment text into
# extended grapheme clusters as CRuby does (UAX #29): a combining mark joins
# its base, a pair of regional indicators is one flag, an emoji ZWJ sequence
# and its modifiers are one cluster, conjoining Hangul jamo make a syllable,
# CR LF is one cluster, and an Indic conjunct holds together.
texts = [
  "éx",
  "\u{1F1EF}\u{1F1F5}\u{1F1FA}\u{1F1F8}\u{1F1EB}",
  "\u{1F468}‍\u{1F469}‍\u{1F467} \u{1F44D}\u{1F3FD}!",
  "각ᄀ각",
  "a\r\nb\n\rc",
  "क्षि x",
  "؀١ กำ",
  "plain ascii",
  "",
  "a\xFFé\xFF́",
]
texts.each do |t|
  p t.grapheme_clusters
  n = 0
  t.each_grapheme_cluster { |g| n += g.bytesize }
  p n == t.bytesize
end

s = +"g̈o"
p s.each_grapheme_cluster.to_a
p s.each_grapheme_cluster
p s.grapheme_clusters { |g| g }
p "é".b.grapheme_clusters

# a String held as a boxed value walks the same way
vals = ["x́y", 1]
v = vals[ARGV.size]
p v.grapheme_clusters
v.each_grapheme_cluster { |g| print g.inspect, " " }
puts
p v.each_grapheme_cluster.map(&:size)
