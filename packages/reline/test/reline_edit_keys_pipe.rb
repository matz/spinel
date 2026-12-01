# Reline's line editor driven through pipes with the ANSI IO (TERM=xterm):
# the keys arrive as bytes, so backspace, Ctrl-A, Ctrl-K and the history
# keys edit the line as they would on a terminal, and the rendering goes to
# a pipe that is drained and dropped.
ENV["TERM"] = "xterm"
ENV["INPUTRC"] = File::NULL
require "reline"
in_r, in_w = IO.pipe
out_r, out_w = IO.pipe
drain = Thread.new { out_r.read }
Reline.input = in_r
Reline.output = out_w
# "helo" then a backspace, "lo": hello
in_w.write "helo\x7Flo\n"
# Ctrl-A then Ctrl-K after typing: an empty line
in_w.write "gone\x01\x0B\n"
# up arrow recalls the first line of the history
in_w.write "\e[A\n"
in_w.close
p Reline.readline("> ", true)
p Reline.readline("> ", true)
p Reline.readline("> ", true)
p Reline::HISTORY.to_a
out_w.close
drain.join
p drain.value.include?("hello")
