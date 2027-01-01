# spinel: share
# spinel: gc-stress
require "strscan"

# Rewriting a prefix can change its character count without moving pos.
text = +"éaaé"
s = StringScanner.new(text)
s.pos = 4
p s.charpos
copy = s.dup
text[0] = "aa"
p [s.pos, s.charpos, copy.charpos]
text.replace("ééé")
p [s.charpos, s.charpos]
text.replace("aaaax" * 40 + "é")
p [s.rest.bytesize, s.charpos]
s.pos = 5
p s.charpos
