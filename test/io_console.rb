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
