# io/console's cursor and screen methods write CRuby's VT100 sequences to
# any IO (a pipe here) and answer the IO; a mode out of range is an
# ArgumentError.
require "io/console"
r, w = IO.pipe
p w.goto(2, 5).equal?(w), w.cursor_up(3).equal?(w), w.beep.equal?(w)
w.cursor_down(0); w.cursor_left(2); w.cursor_right(-4); w.goto_column(7)
w.cursor = [1, 1]
w.erase_line(0); w.erase_line(nil); w.erase_screen(3); w.clear_screen
w.scroll_forward(2); w.scroll_backward(3); w.scroll_forward(0)
w.close
p r.read
[-> { IO.pipe[1].erase_line(3) }, -> { IO.pipe[1].erase_screen(-1) }, -> { IO.pipe[1].erase_line("1") },
 -> { IO.pipe[1].cursor = [1] }].each do |l|
  l.call
rescue ArgumentError => e
  p [e.class, e.message]
end
# beep reaches a regular file at once, as CRuby's write of the bell does
require "tmpdir"
path = File.join(Dir.tmpdir, "sp_beep_#{Process.pid}")
f = File.open(path, "w")
f.beep
p File.size(path)
f.close
File.delete(path)
