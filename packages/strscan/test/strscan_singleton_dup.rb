require "strscan"
# A StringScanner with a singleton method is still copied by dup.
s = StringScanner.new("abc def")
def s.hi = 1
s.scan(/\w+/)
d = s.dup
p d.pos, d.rest, s.hi
