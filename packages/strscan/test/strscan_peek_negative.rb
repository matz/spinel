# peek with a negative length raises ArgumentError before the end of the
# string: it answered "".
require "strscan"

ss = StringScanner.new("ab")
[-1, -5].each do |n|
  begin
    p ss.peek(n)
  rescue ArgumentError => e
    p e.message
  end
end
p ss.pos
p ss.peek(0)
p ss.peek(1)
p ss.peek(9)
boxed = [ss, 1].first
begin
  p boxed.peek(-1)
rescue ArgumentError => e
  p e.message
end
# at the end any length answers ""
ss.terminate
p ss.peek(-1)
p ss.peek(1)
