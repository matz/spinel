module FirstHook
  def _fork
    pid = super
    $first = pid.zero? ? :child : :parent
    pid
  end
end
module SecondHook
  def _fork
    pid = super
    $second = $first
    pid
  end
end
Process.singleton_class.prepend(FirstHook)
Process.singleton_class.prepend(SecondHook)
pid = fork do
  p [$first, $second]
end
Process.wait(pid)
p [$?.exitstatus, $first, $second]
pid = Kernel.fork
if pid.nil?
  p [$first, $second, pid]
  STDOUT.flush
  exit! 7
end
Process.wait(pid)
p $?.exitstatus
block = proc { p [$first, $second] }
Process.wait(Process.fork(&block))
pid = Process._fork
if pid == 0
  p [$first, $second, pid]
  STDOUT.flush
  exit! 0
end
Process.wait(pid)
class Other
  def fork = :mine
  def call = fork
end
p Other.new.call

# An override can return in the parent without creating a process.
module Process
  def self._fork = 123
end
p Process.public_send(:fork)
