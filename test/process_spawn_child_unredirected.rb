def t(label, *args, **opts)
  Process.wait(Process.spawn("true", *args, **opts))
  puts "#{label}: ok"
rescue Exception => e
  puts "#{label}: #{e.class} #{e.message}"
end

N = "/dev/null"
t "err to out", err: [:child, :out]
t "err to out, out file", err: [:child, :out], out: N
t "err to out, out err", err: [:child, :out], out: :err
t "err to out, out int", err: [:child, :out], out: 2
t "err to out, out close", err: [:child, :out], out: :close
t "out to err", out: [:child, :err]
t "out to err, err file", out: [:child, :err], err: N
t "out to in", out: [:child, :in]
t "out to in, in file", out: [:child, :in], in: N
t "err to 1", err: [:child, 1]
t "err to 1, out file", err: [:child, 1], out: N
t "err to 2", err: [:child, 2], out: N
t "err to err", err: [:child, :err]
t "5 to 7", 5 => [:child, 7]
t "5 to 7, 7 file", 5 => [:child, 7], 7 => N
t "5 to 1", 5 => [:child, 1]
t "5 to 1, out file", 5 => [:child, 1], out: N
t "7 to 1, group", 7 => [:child, 1], [:out, :err] => N
t "err to out, group", err: [:child, :out], [:out, 9] => N
t "err to out, io key", err: [:child, :out], STDOUT => N
t "err to out, group of keys", [:err, 9] => [:child, :out]
t "err to out, group with out", [:err, 9] => [:child, :out], out: N

require "tmpdir"
F = File.join(Dir.tmpdir, "spinel_system_int_keys.txt")
system("sh", "-c", "echo O; echo E >&2", 2 => 1, 1 => F)
puts File.read(F).lines.sort
system("sh", "-c", "echo O; echo E >&2", 2 => 1, out: F)
puts File.read(F).lines.sort
system("sh", "-c", "echo O; echo E >&2", 2 => :out, :out => F, unsetenv_others: false)
puts File.read(F).lines.sort
p system("sh", "-c", "exit 3", 2 => 1, 1 => F, exception: false)
p((system("nosuchcommand_xyz", 2 => 1, 1 => F, exception: true) rescue $!.class))
File.delete(F)
