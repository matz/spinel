# A standard stream reopened on an end of IO.pipe (O_NONBLOCK, as CRuby
# makes it) reaches a program the process becomes or starts blocking, as
# CRuby hands it over: the program reads what comes later instead of
# failing its read with EAGAIN.

# Kernel#exec, with its words and through a shell line, and Process.exec
[['cat'], ['tr a-z A-Z'], :process].each do |how|
  r, w = IO.pipe
  b = fork do
    $stdin.reopen(r); r.close; w.close
    case how
    when :process then Process.exec('cat')
    else exec(*how)
    end
  end
  r.close
  sleep 0.2
  w.puts "late #{how.inspect}"
  w.close
  Process.wait b
  p $?.exitstatus
end

# a reopened stdout: the program's writes do not fail on a full pipe
r, w = IO.pipe
a = fork { $stdout.reopen(w); r.close; w.close; exec('sh', '-c', 'head -c 200000 /dev/zero') }
w.close
sleep 0.2
p r.read.bytesize
r.close
Process.wait a
p $?.exitstatus

# system, a backtick and spawn from a process whose stdin is a reopened pipe
[:system, :backtick, :spawn].each do |how|
  r, w = IO.pipe
  c = fork do
    $stdin.reopen(r); r.close; w.close
    case how
    when :system then system("cat")
    when :backtick then print `cat`
    when :spawn then Process.wait(spawn("cat"))
    end
    p $?.exitstatus
    exit!(0)
  end
  r.close
  sleep 0.2
  w.puts "late #{how}"
  w.close
  Process.wait c
end
