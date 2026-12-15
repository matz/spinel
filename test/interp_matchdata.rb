# Interpolation converts a MatchData by its to_s, the whole match, and an
# unmatched $~, $& or group by nil's to_s, the empty string
"abc" =~ /z/
p "<#{$~}>", "<#{$&}>", "<#{$1}>"
"abc" =~ /(b)(x)?/
p "<#{$~}>", "<#{$&}>", "<#{$1}>", "<#{$2}>"
m = "abc".match(/b/)
n = "abc".match(/z/)
p "<#{m}>", "<#{n}>"
m2 = /(?<x>c)/.match("abc")
puts "#{m2} #{m2.to_s}"
def frame = "<#{$~}>"
p frame
p :"s#{$~}"
