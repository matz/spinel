$stdout.sync = true
require "tmpdir"
sh = ["sh", "-c", "echo o; echo e >&2"]
path = File.join(Dir.tmpdir, "spinel_redirect_symbol_#{Process.pid}")
pid = Process.spawn(*sh, err: :out, out: path)
Process.wait(pid)
p File.read(path)
pid = Process.spawn(*sh, err: [:child, :out], out: path)
Process.wait(pid)
p File.read(path)
pid = Process.spawn(*sh, err: 1, out: path)
Process.wait(pid)
p File.read(path)
pid = Process.spawn("sh", "-c", "echo o; echo e", err: :err, out: path)
Process.wait(pid)
p File.read(path)
File.delete(path)
pid = Process.spawn("sh", "-c", "echo to_err >&2", err: :out)
Process.wait(pid)
pid = Process.spawn("sh", "-c", "echo from_in", out: :out)
Process.wait(pid)
begin
  Process.spawn(*sh, err: :bogus)
rescue ArgumentError => e
  p e.message
end
