# Spinel bundled `pty` -- a carried-C spin package (Path B).
#
# PTY.spawn runs a command on a new pseudo-terminal, as CRuby's ext/pty does:
#
#   reader, writer, pid = PTY.spawn([env,] command..., chdir: nil)
#
# The child is a session leader with the terminal's slave as its controlling
# terminal and as stdin, stdout and stderr. `reader` and `writer` are the
# master, on two descriptors, both close-on-exec. `env` is laid over the
# current environment as for Process.spawn (a nil value unsets the name), and
# one String with a shell character runs through /bin/sh -c. A command that
# cannot be executed raises its Errno at the call (Errno::ENOENT), and so does
# a chdir: directory the child cannot enter. Reading the
# master after the child has gone raises Errno::EIO on Linux, as under CRuby.
#
# No command runs the login shell ($SHELL, else the password entry's), as
# in CRuby. With a block, the block is given the three and the call answers
# nil; both descriptors stay open, and the child is reaped if it has ended,
# detached if not. An answer that is an Array or nil would make every caller's
# reader and writer boxed values that lose IO methods only a typed IO has
# (close_on_exec?), so the block form is a method of its own, __spawn_block,
# which the compiler calls for a `PTY.spawn(...) { }` (lower_pty_spawn_block).
# A block passed as `&blk`, or a call through a value that is not a
# constant naming PTY, raises NotImplementedError. What is absent is absent the way a subset is:
# PTY.check and PTY.getpty are not here, so a program that calls them does
# not compile. The terminal's size is IO#winsize= on the master
# (`require "io/console"`).
#
#   master, slave = PTY.open
#
# opens a terminal without starting anything on it: the master an IO, the
# slave a File by the device's path, as CRuby's. With a block, the block is
# given the two and answers the call, and both are closed after it.
module PTY
  # what CRuby's PTY.check raises for a child that has ended
  class ChildExited < RuntimeError
    attr_reader :status
  end

  module Native
    native_lib "pty"
    native_obj "packages/pty/sp_pty.o"
    native_func :open_master, [],                      :int, "sp_pty_open_master"
    native_func :dup_fd,      [:int],                  :int, "sp_pty_dup"
    native_func :spawn_child, [:int, :int, :any, :any, :any], :int, "sp_pty_spawn_child"
    native_func :slave_name,  [:int],                  :string, "sp_pty_slave_name"
  end

  # PTY.open: a new terminal's master (an IO) and slave (a File by the
  # device's path), both close-on-exec and synchronous, the slave opened
  # without becoming the controlling terminal; where the slave cannot be
  # opened, the master is closed before the error goes on. With a block, the
  # block is given the two and its value is the answer; both are closed after
  # it, as in CRuby.
  def self.open
    master = IO.new(Native.open_master, "r+")
    begin
      slave = File.open(Native.slave_name(master.fileno), File::RDWR | File::NOCTTY)
    rescue Exception
      master.close
      raise
    end
    master.sync = true
    slave.sync = true
    return [master, slave] unless block_given?
    begin
      yield master, slave
    ensure
      slave.close unless slave.closed?
      master.close unless master.closed?
    end
  end

  def self.spawn(*args, chdir: nil)
    env = nil
    env = args.shift if args[0].is_a?(Hash)
    raise NotImplementedError, "PTY.spawn takes a block only written at a call whose receiver names PTY (PTY.spawn(...) { })" if block_given?
    # Each native call closes the descriptors it is handed if it raises, and
    # the writer exists before the child does: a failed spawn leaves nothing
    # open and no child behind.
    master = Native.open_master
    writer_fd = Native.dup_fd(master)
    pid = Native.spawn_child(master, writer_fd, env, args, chdir)
    reader = IO.new(master, "r")
    writer = IO.new(writer_fd, "w")
    writer.sync = true
    [reader, writer, pid]
  end

  # PTY.spawn(...) { |reader, writer, pid| }
  def self.__spawn_block(*args, chdir: nil)
    reader, writer, pid = spawn(*args, chdir: chdir)
    begin
      yield reader, writer, pid
    ensure
      begin
        Process.detach(pid) unless Process.waitpid(pid, Process::WNOHANG)
      rescue Errno::ECHILD
        # the block waited for it
      end
    end
    nil
  end
end
