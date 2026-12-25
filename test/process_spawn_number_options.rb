# The number an option of spawn takes for itself is no descriptor to redirect to.
def status(pid) = Process.waitpid2(pid)[1].exitstatus

p status(Process.spawn("sh", "-c", "exit 4", rlimit_cpu: 10))
File.umask(0o022)
p status(Process.spawn("sh", "-c", "test $(umask) = 0077 && exit 5", umask: 63))
p status(Process.spawn("sh", "-c", "exit 6", in: File::NULL, out: File::NULL, err: File::NULL, rlimit_cpu: 10, umask: 18))
p status(Process.spawn("sh", "-c", "test $(umask) = 0022 && exit 8"))
p system("exit 0", rlimit_cpu: 10)
p system("test $(umask) = 0077", umask: 63, out: File::NULL)

def run(name, seconds, *args)
  status(Process.spawn(name, *args, out: File::NULL, rlimit_cpu: seconds.to_i))
end
p run("sh", 10.0, "-c", "exit 7")

# A redirect to a descriptor that is not open still raises.
[{out: 97}, {2 => 97}, {[:out, :err] => 97}].each do |options|
  Process.spawn("sh", "-c", "exit 0", **options)
rescue Errno::EBADF => e
  puts e.class
end
