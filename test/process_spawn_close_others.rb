# The command gets descriptor 3. The original pipe follows close_others.
r, w = IO.pipe
w.close_on_exec = false
check = 'if test -e /dev/fd/$1; then echo inherited >&3; else echo closed >&3; fi'
[true, false, nil].each do |flag|
  pid = Process.spawn("sh", "-c", check, "sh", w.fileno.to_s, 3 => w, close_others: flag)
  Process.wait(pid)
  p $?.exitstatus
end
Process.wait(spawn("sh", "-c", check, "sh", w.fileno.to_s, 3 => w))
p w.close_on_exec?
w.close
p r.read
r.close

begin
  Process.wait(spawn("true", close_others: 1))
rescue ArgumentError => e
  p e.class
end

r, w = IO.pipe
w.close_on_exec = false
begin
  exec("/sp_missing_#{Process.pid}", "arg", close_others: true)
rescue Errno::ENOENT
  w.puts "still open"
  p r.gets
end
w.close_on_exec = false
exec("sh", "-c", 'if test -e /dev/fd/$1; then echo inherited; else echo closed; fi',
     "sh", w.fileno.to_s, close_others: true)
