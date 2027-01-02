# encoding: binary
# The literals of this file are binary in CRuby: no search below is between
# two encodings.
s = "\xC3\xA9\xFF".b
p "a\xC3\xA9".match?(/\xFF/n), "a\xC3\xA9".split(/\xFF/n).map(&:bytes)
p s =~ /é/
p s.gsub(/é/, "x").bytes
p s.scan(Regexp.union("é")).map(&:bytes)
p s.match?("é")
require_relative "regexp_binary_source/utf8"
p Utf8.find(s)
t = "a".b
t.prepend("é")
p t.scan(/\xC3/n).size
