require "strscan"
# The program's String grows through its own name, then the scanner appends.
s = +""
s << "ab " * 100_000
ss = StringScanner.new(s)
p ss.scan(/ab /)
20.times { |i| s << "cd " * (100_000 * (i + 1)) }
ss << "end"
p ss.pos, s.bytesize, ss.string.equal?(s)
ss.pos = s.bytesize - 3
p ss.rest
