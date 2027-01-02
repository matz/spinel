# A pattern of a fixed encoding refuses a String with high bytes in another
# encoding, in each method that searches; $~ stays as it was.
require "strscan"

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue Encoding::CompatibilityError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

BIN = "a\xFF\xC3\xA9".b
UTF = "aé"
PAT = /é/
RAW = Regexp.new("\xFF".b)

[[BIN, PAT], [UTF, RAW], [BIN, /a/u], ["abc".b, PAT], ["".b, PAT], [UTF, PAT], [BIN, RAW], [BIN, /a/]].each_with_index do |(s, r), i|
  "zz" =~ /z/
  t("#{i} =~") { s =~ r }
  t("#{i} match") { s.match(r)&.pre_match }
  t("#{i} match pos") { s.match(r, 1)&.begin(0) }
  t("#{i} match?") { s.match?(r) }
  t("#{i} Regexp#match?") { r.match?(s) }
  t("#{i} ===") { r === s }
  t("#{i} case") { case s when r then 1 else 2 end }
  t("#{i} sub") { s.sub(r, "x") }
  t("#{i} sub block") { s.sub(r) { "x" } }
  t("#{i} sub!") { s.dup.sub!(r, "x") }
  t("#{i} gsub") { s.gsub(r, "x") }
  t("#{i} gsub block") { s.gsub(r) { "x" } }
  t("#{i} gsub hash") { s.gsub(r, { "a" => "b" }) }
  t("#{i} scan") { s.scan(r).size }
  t("#{i} scan block") { n = 0; s.scan(r) { n += 1 }; n }
  t("#{i} split") { s.split(r).size }
  t("#{i} index") { s.index(r) }
  t("#{i} rindex") { s.rindex(r) }
  t("#{i} byteindex") { s.byteindex(r) }
  t("#{i} partition") { s.partition(r).map(&:bytesize) }
  t("#{i} rpartition") { s.rpartition(r).map(&:bytesize) }
  t("#{i} slice!") { s.dup.slice!(r)&.bytesize }
  t("#{i} start_with?") { s.start_with?(r) }
  t("#{i} grep") { [s].grep(r).size }
  t("#{i} StringScanner") { StringScanner.new(s).scan_until(r)&.bytesize }
end

"zz" =~ /z/
t("raise") { BIN =~ PAT }
p $~[0]
t("literals") { "\xFF".b.match?(/é/) }
t("Symbol") { :"é" =~ RAW }
t("\\X") { "ab\xFF".b.scan(/\X/) }
t("grapheme_clusters") { "ab\xFF".b.grapheme_clusters }
p(/\X/.source, /\X/.fixed_encoding?)
p "\u1112\u1161\u11AB\u1100\u1173\u11AFa".scan(/\X/).map(&:size), "\uAC00\u11A8\u1100".scan(/\X/).map(&:size)

# a String that becomes a pattern carries its own encoding
RAWE = "\xC3\xA9".b
t("String match") { BIN.match(RAWE)&.begin(0) }
t("String match pos") { BIN.match(RAWE, 1)&.begin(0) }
t("String match?") { BIN.match?(RAWE) }
t("String scan") { BIN.scan(RAWE) }
t("String gsub hash") { BIN.gsub(RAWE, { RAWE => "1" }) }
t("String other") { UTF.match?(RAWE) }
t("interpolated") { [BIN =~ /#{RAWE}/, /#{RAWE}/.encoding] }
t("interpolated other") { UTF =~ /#{RAWE}/ }
[BIN, "abc"].each { |s| t("boxed") { [s, 1][0].match(RAWE)&.begin(0) } }

# a String forced to the encoding of a /e or /s pattern
euc = "\xC3\xA9".dup.force_encoding(Encoding::EUC_JP)
sjis = "\xC3\xA9".dup.force_encoding(Encoding::Windows_31J)
t("euc") { /./e.match(euc).to_a.map(&:bytes) }
t("euc interpolated") { /#{/./}/e.match(euc).to_a.map(&:bytes) }
t("euc scan") { euc.scan(/./e).map(&:bytes) }
t("sjis") { [/\A/s.match?(sjis), sjis =~ /a/s, sjis.sub(/\A/s, "b").bytes] }

# an ASCII binary String takes the encoding of what prepend and insert add
t("prepend") { s = "a".b; s.prepend("é"); [s =~ /é/, s.encoding] }
t("prepend two") { s = "a".b; s.prepend("é", "b"); [s =~ /é/, s.encoding] }
t("boxed prepend") { s = ["a".b, 1][ARGV.size]; s.prepend("é"); [s =~ /é/, s.encoding] }
t("boxed insert") { s = ["a".b, 1][ARGV.size]; s.insert(1, "é"); [s =~ /é/, s.encoding] }

# a start outside the String is a miss ahead of the encoding, but for the methods that take one past the end as the end
[[BIN, PAT], [UTF, RAW], ["\xFFab", /a/]].each_with_index do |(s, r), i|
  [-9, 1, 9].each do |at|
    t("#{i} match? #{at}") { [s.match?(r, at), r.match?(s, at)] }
    t("#{i} index #{at}") { s.index(r, at) }
    t("#{i} byteindex #{at}") { s.byteindex(r, at) }
    t("#{i} match #{at}") { s.match(r, at) }
    t("#{i} Regexp#match #{at}") { r.match(s, at) }
    t("#{i} rindex #{at}") { s.rindex(r, at) }
    t("#{i} byterindex #{at}") { s.byterindex(r, at) }
  end
end

# a Hangul syllable with a final takes no vowel
p ["\uAC01\u1161", "\uAC00\u1161\u11A8", "\uAC01\u11A8\u1161", "\u1100\uD7A3\u11A8", "\uD788\u1161"].map { |s| s.scan(/\X/).map(&:size) }
