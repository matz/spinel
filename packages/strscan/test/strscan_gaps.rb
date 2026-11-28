# StringScanner#pointer/pointer=, #bol?/#beginning_of_line?, #size,
# #scan_full/#search_full, #fixed_anchor?, #scan_integer and #inspect.
require "strscan"

s = StringScanner.new("ab\ncd 42 -7 0x1f zz")
p s.pointer, s.bol?, s.inspect
s.pointer = 2
p s.pos, s.beginning_of_line?
s.pointer = 3
p s.bol?, s.inspect
p s.scan_full(/cd/, false, true), s.pos
p s.scan_full(/cd/, false, false), s.pos
p s.scan_full(/cd/, true, false), s.pos
p s.search_full(/42/, false, true), s.pos
p s.search_full(/42/, true, false), s.pos
s.scan(/ /)
p s.scan_integer, s.pos
s.scan(/ /)
p s.scan_integer, s.matched
s.scan(/ /)
p s.scan_integer(base: 16)
p s.scan_integer, s.pos
begin
  s.scan_integer(base: 8)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
p s.fixed_anchor?
t = StringScanner.new("key=value")
t.scan(/(\w+)=(\w+)/)
p t.size
t.scan(/x/)
p t.size
t.terminate
p t.inspect
u = StringScanner.new("héllo wörld")
p u.inspect
u.scan(/h./)
p u.inspect
