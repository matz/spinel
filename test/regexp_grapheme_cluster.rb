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
# under /i the cluster's marks are not case-folded: an iota (which U+0345, a
# mark, folds to) stands alone as its own cluster, as CRuby reads it
p "a\u03B9b".scan(/\X/i), "a\u0345b".scan(/\X/i).map { |c| c.codepoints.size }
p "AbC".scan(/\X/i), "ab" =~ /\XB/i
# a joiner joins an emoji to an emoji only (an emoji ZWJ sequence); after a
# letter it extends the letter, and the character after it is its own
p "a\u{200D}b".scan(/\X/).map(&:size), "a\u{200D}\u{1F469}".scan(/\X/).map(&:size)
p "\u{1F469}\u{200D}\u{1F4BB}\u{200D}\u{1F469}".scan(/\X/).map(&:size), "\u{2764}\u{FE0F}\u{200D}\u{1F525}".scan(/\X/).map(&:size)
# on a binary string every byte is its own cluster, the joiner's and the selector's too
p "a\u{200D}b".b.scan(/\X/).map(&:bytesize), "a\u{FE0F}b".b.scan(/\X/).map(&:bytesize), "\u{1F469}\u{200D}\u{1F4BB}".b.scan(/\X/).size
# two joiners in a row break the sequence: the emoji keeps its joiners, the
# next emoji is its own (GB11 asks for one joiner right before it); a mark
# between the emoji and the joiner does not
p "\u{1F469}\u{200D}\u{200D}\u{1F4BB}".scan(/\X/).map(&:size), "\u{1F469}\u{301}\u{200D}\u{1F4BB}".scan(/\X/).map(&:size)
# A skin tone extends the preceding character, including before a joiner.
# A quantifier consumes the complete cluster. A binary subject still walks bytes.
["👍🏽", "👩🏻‍💻👨🏿‍💻", "a🏽", "🧑🏽‍🚀", "👍🏻🏿"].each do |s|
  p s.scan(/\X/) == s.grapheme_clusters
end
p "👩🏻‍💻👍🏽!".match(/\A\X{2}/)[0]
p "👍🏽".b.scan(/\X/).size
# CR and LF stay together even in binary mode, and break before a mark.
p "a\r\nb\r\u0301\n\u0301".scan(/\X/)
p "a\r\nb".b.scan(/\X/n)
# GB4: control characters break before marks, modifiers and joiners.
["\t", "\0", "\u0085", "\u200b", "\u2028", "\u2060"].each do |control|
  p (control + "🏽").scan(/\X/).size, (control + "\u0301").scan(/\X/).size
end
