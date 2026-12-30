# A read can need another buffer fill after consuming the first byte.
def show(label)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
def pipe
  r, w = IO.pipe
  r.timeout = 0.05
  w.write "a"
  yield r, w
  w.close
  r.close
end
pipe { |r, w| show("read") { r.read }; w.write "q"; show("after") { r.getc } }
pipe { |r, w| show("gets") { r.gets }; w.write "q\n"; show("after") { r.gets } }
pipe { |r, w| show("getc") { r.getc }; show("getc") { r.getc } }
pipe { |r, w| show("getbyte") { r.getbyte }; show("getbyte") { r.getbyte } }
pipe { |r, w| show("read n") { r.read(3) }; w.write "q"; show("after") { r.getc } }
pipe { |r, w| r.getc; show("eof?") { r.eof? } }
pipe { |r, w| show("each_char") { r.each_char { |c| p c } } }
pipe { |r, w| show("readlines") { r.readlines } }
pipe { |r, w| show("gets limit") { r.gets(5) } }

# readpartial and sysread wait on past the timeout
%w[readpartial sysread].each do |m|
  r, w = IO.pipe
  r.timeout = 0.05
  late = Thread.new { sleep 0.2; w.write "late"; w.close }
  show(m) { r.public_send(m, 3) }
  late.join
  r.close
end
