# A character cut off at the end of a String is no grapheme cluster: the walk
# ends ahead of it. A byte that starts no character is a cluster of its own.
def walk(s)
  r = []
  s.each_grapheme_cluster { |c| r << c }
  n = 0
  s.each_grapheme_cluster { n += 1 }
  p [s, s.grapheme_clusters, r == s.grapheme_clusters, n, s.each_grapheme_cluster.to_a.size]
end

["\xE3", "a\xE3", "\xE3a", "a\xE3b", "a\xE3\x81b", "aあ\xE3", "aあ\xE3\x81",
 "ab\xFFcd", "ab\xFF", "e\u0301\xE3x", "\u{1F468}\u200D\xE3", "\r\xE3",
 "a\xF0\x9F\x91", "a\xF0\x9F", "a\xF0", "あ\x80い", "あ\x80", "a\xC3", "a\xC0",
 "a\xE0\x80", "a\xE0\xA0", "a\xED\xA0", "a\xED\x9F", "a\xF0\x80\x80", "a\xF4\x90",
 "a\xF4\x8F", "a\xF5\x80", "a\u0301\x81", "\xE3\x81a\xE3\x81", "", "aあ"].each { |s| walk(s) }

p "aあb".byteslice(0, 2).grapheme_clusters
p "aあb".byteslice(0, 2).grapheme_clusters.sum { |c| c.ord }
p "a\xE3".b.grapheme_clusters

# a receiver of a type known only at run time
[["aあ\xE3", 1], [[1], 2]].each do |v, _|
  next unless v.respond_to?(:grapheme_clusters)
  p v.grapheme_clusters
  v.each_grapheme_cluster { |c| p c }
end
