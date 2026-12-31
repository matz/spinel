# spawn, system and exec raise ArgumentError for an option key that names
# no option, before they run the command, as CRuby does. An anonymous
# Struct does not turn the check off.
ANON = Struct.new(:x).new(1)
[{ bogus: 1 }, { rlimit_foo: 1 }, { exception: true }, { in: :close, bogus: 1 }, { __sp_popen: false, bogus: 1 }].each do |h|
  begin
    pid = spawn("sh", "-c", "echo ran", h)
    Process.wait(pid)
    puts "no error"
  rescue ArgumentError => e
    puts "spawn: #{e.message}"
  end
end
begin
  system("sh", "-c", "echo ran", bogus: 1)
rescue ArgumentError => e
  puts "system: #{e.message}"
end
p system("sh", "-c", "exit 0", exception: true)
begin
  exec("sh", "-c", "echo ran", bogus: 1)
rescue ArgumentError => e
  puts "exec: #{e.message}"
end
begin
  exec("sh", "-c", "echo ran", true => 1)
rescue ArgumentError => e
  puts "exec: #{e.message}"
end
pid = spawn("sh", "-c", "echo ok", rlimit_nofile: Process.getrlimit(:NOFILE), umask: 0o22, close_others: true, pgroup: true)
Process.wait(pid)
puts "done"
