# grapheme_clusters / each_grapheme_cluster over text whose clusters are
# its characters.
p "hello".grapheme_clusters
acc = []
"abc".each_grapheme_cluster { |ch| acc << ch }
p acc
p "ab".each_grapheme_cluster.to_a
