# Process.detach, spliced by the parser when a program (or a library it
# requires) names it: a thread that reaps the child and whose value is its
# Process::Status, as CRuby's Process::Waiter is (#7203). The thread waits
# through the scheduler, so it does not hold up the program's other threads.
# The waiter keeps the child's pid, which its #pid answers; any other thread
# has no #pid, as in CRuby. (The NoMethodError is raised outside Thread,
# where a bare raise would be Thread#raise.) It comes in for a call of
# Process.detach, or of what may reach it through Process by a name only the
# run knows, not for any method named detach: it starts a Thread. (A call named
# pid still brings it in, for Thread#pid: a boxed IO's pid is typed by it.)
# boot-entries: m:pid r:Process.detach r:Process.send r:Process.public_send r:Process.__send__ r:Process.method r:Process.public_method r:Process.singleton_method r:Process.respond_to? r:Process.methods r:Process.singleton_methods
module Process
  def self.detach(pid)
    waiter = Thread.new { Process.waitpid2(pid)[1] }
    waiter[:__process_waiter_pid] = pid
    waiter
  end

  def self.__no_waiter_pid
    raise NoMethodError, "undefined method 'pid' for an instance of Thread"
  end
end

class Thread
  def pid
    self[:__process_waiter_pid] || Process.__no_waiter_pid
  end
end
