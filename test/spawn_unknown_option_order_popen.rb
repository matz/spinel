# The checks of spawn's redirections come ahead of the check of unknown
# keys, as in CRuby; uid: and gid: are options; IO.popen ignores the keys
# that are no spawn option.
begin
  pid = spawn("sh", "-c", "echo ran", out: :nope, bogus: 1)
  Process.wait(pid)
rescue ArgumentError => e
  puts "spawn: #{e.message}"
end
pid = spawn("sh", "-c", "echo uid", uid: Process.uid, gid: Process.gid)
Process.wait(pid)
p system("sh", "-c", "exit 0", uid: Process.uid)
p IO.popen("echo hi", external_encoding: "UTF-8", &:read)
p IO.popen("echo hi", binmode: true, &:read)
p IO.popen("echo hi", bogus: 1, rlimit_foo: 1, exception: true, &:read)
p IO.popen("echo hi", chdir: "/", &:read)
p IO.popen("echo hi", __sp_popen: false, &:read)
p IO.popen("echo hi", __sp_popen: nil, &:read)
begin
  spawn("sh", "-c", "echo ran", __sp_popen: true, bogus: 1)
rescue ArgumentError => e
  puts "spawn: #{e.message}"
end
