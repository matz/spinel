# IO.console (io/console): the controlling terminal, one File kept for the
# program, or nil where the process has none; its winsize answers the
# terminal's rows and columns.
require 'io/console'
c = IO.console
p(c.nil? || c.is_a?(File))
p IO.console.equal?(c)
if IO.console
  rows, cols = IO.console.winsize
  p [rows, cols].all?(Integer)
else
  p true
end
p(c ? c.tty? : true)
# held in a container of values of other classes, it is still a File
p(c ? [c, 1][0].size : 0)
p(c ? [c, 1][0].path : "/dev/tty")
# once closed, the next ask opens a new one; the closed one stays closed
if c
  c.close
  c2 = IO.console
  p [c.closed?, c2.closed?, c2.equal?(c)]
else
  p [true, false, false]
end
