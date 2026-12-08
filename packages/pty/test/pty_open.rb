# PTY.open: a new pseudo-terminal's master and slave, as CRuby's ext/pty
# answers them.
#
# What is pinned: the master is an IO and the slave a File named by the
# terminal's device path, the slave is a terminal, what is written to the
# slave reads back from the master (the terminal turns "\n" into "\r\n"),
# what is written to the master reaches the slave, the size set on the slave
# reads back, both are close-on-exec and synchronous, and the block form answers the
# block's value and closes both after it.
require "pty"
require "io/console"

# Read until `marker` has arrived: what the terminal holds may come in more
# than one read. Where nothing more comes within 5 seconds, what did arrive is
# answered, for the comparison to show.
def read_until(io, marker)
  out = ""
  out = out + io.readpartial(64) while !out.end_with?(marker) && IO.select([io], nil, nil, 5)
  out
end

master, slave = PTY.open
p master.class, slave.class
p slave.path.start_with?("/dev/")
p slave.tty?, master.tty?
slave.winsize = [24, 80]
p slave.winsize
slave.write "out\n"
p read_until(master, "out\r\n")
master.write "in\n"
p slave.gets
p master.close_on_exec?, slave.close_on_exec?
# both are synchronous: a prompt written without a newline is on the master
# at once
p master.sync, slave.sync
slave.write "prompt> "
p read_until(master, "prompt> ")
slave.close
master.close
kept = nil
r = PTY.open do |m, s|
  kept = [m, s]
  s.write "blk\n"
  read_until(m, "blk\r\n")
end
p r
p kept.map(&:closed?)
