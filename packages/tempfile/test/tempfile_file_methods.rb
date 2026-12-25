# The IO methods a Tempfile hands to the File it holds: these raised NoMethodError.
require "tempfile"
def mk = Tempfile.new("foo").tap { |t| t.write("hello\nworld\n"); t.rewind }
def t(n)
  print n, " "
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t(1) { mk.lstat.size }
t(2) { mk.atime.class }
t(3) { mk.ctime.class }
t(4) { mk.birthtime.class }
t(6) { mk.flock(File::LOCK_EX) }
t(7) { x = mk; x.ungetbyte(65); x.read }
t(8) { mk.sysread(3) }
t(9) { x = mk; [x.syswrite("QQ"), File.read(x.path)] }
t(10) { x = mk; [x.sysseek(2), x.sysread(2)] }
t(11) { mk.read_nonblock(3) }
t(12) { mk.write_nonblock("a") }
t(13) { mk.pread(3, 1) }
t(14) { mk.pwrite("Q", 1) }
t(15) { mk.each_codepoint.first(2) }
t(16) { mk.fdatasync }
t(17) { mk.tty? }
t(18) { mk.isatty }
t(19) { mk.to_i.class }
t(20) { mk.pid }
t(21) { mk.internal_encoding }
t(22) { mk.set_encoding("BINARY").class }
t(24) { mk.close_read }
t(25) { mk.close_write }
t(26) { mk.advise(:normal, 0, 0) }
t(27) { mk.autoclose? }
t(28) { x = mk; x.autoclose = false; x.autoclose? }
t(29) { mk.close_on_exec? }
t(30) { x = mk; x.close_on_exec = false; x.close_on_exec? }
t(31) { mk.fcntl(1) }
t(33) { mk.timeout }
t(34) { x = mk; x.timeout = 2.5; x.timeout }
t(35) { mk.sysread(100) }
t(36) { x = mk; x.sysread(100); x.sysread(1) }
t(37) { a = []; mk.each_codepoint { |c| a << c }; a.size }
t(38) { x = mk; x.close; x.sysread(1) }
t(39) { x = mk; x.set_encoding("BINARY"); x.read.encoding }
