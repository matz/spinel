# Regexp#inspect escaped a `/` only when the byte before it was no
# backslash, so one after an escaped backslash stayed bare; an unknown
# option letter was named alone, where CRuby names the whole option
# string; and Regexp.last_match(obj) converted obj before asking whether
# a match exists, where CRuby answers nil first.
p Regexp.new('\\\/').inspect, Regexp.new('a\\\\/b').inspect, Regexp.new('\\\\\\\\/').inspect, /a\\\/b/.inspect
p Regexp.new('a\/b').inspect, Regexp.new('a/b').inspect, Regexp.new('\\\\\\/').inspect, Regexp.new('/').inspect
def t; yield; rescue ArgumentError => e; e.message; end
p t { Regexp.compile('Hi', 'mjx') }, t { Regexp.new('Hi', 'ixq') }, t { Regexp.new('Hi', 'e') }, t { Regexp.new('Hi', 'ix') }
/foo/ =~ "TEST123"
p Regexp.last_match, Regexp.last_match(1), Regexp.last_match(Object.new), Regexp.last_match("x"), Regexp.last_match(:x)
/(?<x>T)/ =~ "TEST123"
p Regexp.last_match(0), Regexp.last_match("x"), Regexp.last_match(:x), Regexp.last_match(1)
begin
  Regexp.last_match(Object.new)
rescue TypeError => e
  p e.message
end
