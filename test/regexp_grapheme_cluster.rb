# \X, the extended grapheme cluster, as this engine reads it: a character with
# the marks, joiner sequences and variation selectors that follow it, or a
# pair of regional indicators (a flag). The clusters a line editor or a width
# counter meets: accented letters, emoji sequences, flags, and the plain
# characters between them. A quantifier after it binds the whole cluster.
strs = ["éX", "👩‍💻x", "👩💻", "a️b", "🇯🇵a", "abc", "", "́"]
strs.each { |s| p s.scan(/\X/).map { |c| c.codepoints.size } }
p "ééX".scan(/\X{2}/).map(&:size)
p "👩‍💻x" =~ /\A\X\X\z/, "👩💻" =~ /\A\X\z/
p "éX".gsub(/\X/) { |c| c.size.to_s }
p "x🇯🇵y".split(/(\X)/).reject(&:empty?).size
p "ab".match?(/\X\X/), "áb".match(/(\X)(\X)/)[1].codepoints
p "é".b.scan(/\X/).size   # a binary string: one byte each
