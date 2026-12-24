# A frozen StringIO raises FrozenError from every call that reads or changes
# its state, its position included, as CRuby's does.
require "stringio"
def t(n) = (io = StringIO.new(+"ab\ncd"); io.freeze; begin; r = yield(io); puts "#{n} ok #{r.inspect[0,30]}"; rescue => e; puts "#{n} #{e.class} #{e.message.sub(/0x\h+/,'X')}"; end)
t("string") { |i| i.string }
t("string=") { |i| i.string = +"a" }
t("pos") { |i| i.pos }
t("tell") { |i| i.tell }
t("size") { |i| i.size }
t("length") { |i| i.length }
t("lineno") { |i| i.lineno }
t("lineno=") { |i| i.lineno = 1 }
t("write") { |i| i.write("a") }
t("write0") { |i| i.write }
t("write2") { |i| i.write("a", "b") }
t("<<") { |i| i << "a" }
t("puts0") { |i| i.puts }
t("puts") { |i| i.puts "a" }
t("print") { |i| i.print "a" }
t("putc") { |i| i.putc "a" }
t("putc1") { |i| i.putc 65 }
t("printf") { |i| i.printf("a") }
t("flush") { |i| i.flush.class }
t("fsync") { |i| i.fsync }
t("sync") { |i| i.sync }
t("sync=") { |i| i.sync = true }
t("read") { |i| i.read }
t("read1") { |i| i.read(1) }
t("read0") { |i| i.read(0) }
t("readn") { |i| i.read(nil) }
t("gets") { |i| i.gets }
t("gets1") { |i| i.gets("a") }
t("readline") { |i| i.readline }
t("readlines") { |i| i.readlines }
t("getc") { |i| i.getc }
t("getbyte") { |i| i.getbyte }
t("readbyte") { |i| i.readbyte }
t("readchar") { |i| i.readchar }
t("rewind") { |i| i.rewind }
t("seek") { |i| i.seek(1) }
t("truncate") { |i| i.truncate(1) }
t("eof?") { |i| i.eof? }
t("close") { |i| i.close }
t("closed?") { |i| i.closed? }
t("close_read") { |i| i.close_read }
t("close_write") { |i| i.close_write }
t("closed_read?") { |i| i.closed_read? }
t("closed_write?") { |i| i.closed_write? }
t("ungetc") { |i| i.ungetc("a") }
t("ungetcn") { |i| i.ungetc(nil) }
t("ungetbyte") { |i| i.ungetbyte(65) }
t("binmode") { |i| i.binmode.class }
t("isatty") { |i| i.isatty }
t("reopen") { |i| i.reopen(+"z").class }
t("external_encoding") { |i| i.external_encoding }
t("internal_encoding") { |i| i.internal_encoding }
t("set_encoding") { |i| i.set_encoding("UTF-8").class }
t("each_line") { |i| i.each_line { } .class }
t("each_char") { |i| i.each_char { } .class }
t("each_byte") { |i| i.each_byte { } .class }
t("each_cp") { |i| i.each_codepoint { } .class }
t("readpartial") { |i| i.readpartial(1) }
t("readpartial -1") { |i| i.readpartial(-1) }
t("read_nonblock -1") { |i| i.read_nonblock(-1) }
t("sysread") { |i| i.sysread(1) }
t("syswrite") { |i| i.syswrite("a") }
t("fileno") { |i| i.fileno }
t("pid") { |i| i.pid }
t("inspect") { |i| i.inspect.class }
t("frozen?") { |i| i.frozen? }
t("eof") { |i| i.eof }
t("dup") { |i| i.dup.class }

class Named < StringIO
end
begin
  Named.new(+"a").freeze.read
rescue FrozenError => e
  puts e.message.sub(/0x\h+/, "X")
end
io = StringIO.new(+"a")
io.close
begin
  io.each_line
rescue IOError => e
  puts e.message
end
