# [:child, fd] is the child's descriptor after its redirects, whichever the order they are written in.
require "tmpdir"
$stdout.sync = true
path = File.join(Dir.tmpdir, "spinel_child_redirect_#{Process.pid}")
two = ["sh", "-c", "echo out; echo err >&2"]
system(*two, out: [:child, :err], err: path)
p File.read(path)
Process.wait(spawn(*two, out: [:child, :err], err: path))
p File.read(path)
system(*two, err: [:child, :out], out: path)
p File.read(path)
system(*two, 1 => [:child, 2], 2 => path)
p File.read(path)
system(*two, out: path, err: [:child, 1])
p File.read(path)
system("echo a", out: [:child, :err], err: :out)
Process.wait(spawn("echo b", out: [:child, :err], err: :out))
File.delete(path)
