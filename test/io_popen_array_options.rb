require "tmpdir"
p IO.popen(["echo", "hi", { err: [:child, :out] }], &:read)
p IO.popen(["echo", "hi", {}], &:read)
p IO.popen(["echo", "hi", { chdir: "/" }], &:read)
p IO.popen(["echo", "hi"], err: [:child, :out], &:read)
p IO.popen([{ "X" => "1" }, "sh", "-c", "echo $X"], &:read)
cmd = ["sh", "-c", "echo out; echo err >&2"]
p IO.popen([*cmd, { err: [:child, :out] }], &:read)
p IO.popen(cmd, err: [:child, :out], &:read)
p IO.popen([{ "POPEN_V" => "ev" }, "sh", "-c", "echo $POPEN_V"], &:read)
p IO.popen([{ "POPEN_V" => "ev" }, "sh", "-c", "echo $POPEN_V; pwd", { chdir: "/" }], &:read)
p IO.popen(["sh", "-c", "echo o; echo e >&2", { err: File::NULL }], &:read)
p IO.popen(["sh", "-c", "echo o"], "r", &:read)
p IO.popen(["echo", "k", {}], &:read)
p IO.popen([{}, "echo", "e"], &:read)
p IO.popen("echo str", &:read)
p IO.popen(["echo", "a b"], &:read)
p IO.popen(["sh", "-c", "echo $X", { unsetenv_others: true }], &:read)
p IO.popen(["sh", "-c", "cat >/dev/null; exit 3", { err: File::NULL }], "w") { |io| io.puts "hi"; 7 }
p $?.exitstatus
out = File.join(Dir.tmpdir, "spinel_popen_array_#{Process.pid}")
IO.popen(["cat", { out: out }], "w") { |io| io.write "to file\n" }
p File.read(out)
File.delete(out)
begin
  IO.popen(["echo", "k", { err: File::NULL }], err: File::NULL, &:read)
  puts "merged"
rescue ArgumentError => e
  p e.message
end
begin
  IO.popen(["echo", "k", { out: File::NULL }], &:read)
rescue ArgumentError => e
  p e.message
end
begin
  IO.popen(["cat", { in: File::NULL }], "w") { |io| io.write "x" }
rescue ArgumentError => e
  p e.message
end
[
  [{ 2 => :close }, { err: [:child, :out] }],
  [{ STDERR => :close }, { err: [:child, :out] }],
  [{ err: :close }, { 2 => [:child, :out] }],
  [{ STDOUT => :close }, {}],
  [{ chdir: "/" }, { chdir: "/" }],
].each do |inner, kw|
  begin
    IO.popen(["echo", "a", inner], **kw, &:read)
  rescue ArgumentError => e
    p e.message
  end
end
p IO.popen(["echo", "a", { 2 => :close }], &:read)
