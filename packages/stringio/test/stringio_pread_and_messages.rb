# #pread, and the messages of #truncate, #reopen and #printf for a wrong argument.
require "stringio"
def t(n); print n, " "; r = yield; p r; rescue => e; puts "#{e.class}: #{e.message}"; end
s = StringIO.new(+"héllo\nab")
t(1) { s.pread(3, 1) }
t(2) { [s.pread(0, 100), s.pread(0,0).encoding, s.pread(2,0).encoding, s.pos] }
t(3) { s.pread(3, 200) }
t(4) { s.pread(-1, 0) }
t(5) { s.pread(3, -1) }
t(6) { b = +"zz"; r = s.pread(3, 2, b); [r, b, r.equal?(b), b.encoding] }
t(7) { s.pread("a", 1) }
t(8) { s.pread(1, "a") }
t(9) { s.pread(nil, 1) }
t(10) { s.pread(100, 6) }
t(11) { StringIO.new(+"a", "w").pread(1, 0) }
t(12) { b = +"zz"; begin; s.pread(3, 200, b); rescue EOFError; end; b }
t(13) { s.pread(2.9, 0.5) }
t(14) { StringIO.new(+"").pread(1, 0) }
t(16) { s.truncate(-1) }
t(17) { s.reopen(nil) }
t(18) { s.printf }
t(19) { StringIO.new.reopen(1) }
t(20) { StringIO.new.reopen(true) }
t(21) { s.pread(1, 0, nil) }
t(22) { s.pread(3, 7) }
t(23) { s.pread(0, -1) }
