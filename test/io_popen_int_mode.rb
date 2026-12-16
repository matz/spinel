# IO.popen with an Integer mode (File::RDONLY / WRONLY / RDWR), literal or run-time
io = IO.popen("cat", File::RDWR)
io.print "z"; io.close_write; p io.read; io.close
m = [File::RDONLY, "r"][ARGV.size]
io = IO.popen("echo x", m); p io.read; io.close
io = IO.popen("cat > /dev/null", File::WRONLY); io.print "q"; io.close; p $?.success?
IO.popen("echo y", File::RDONLY) { |f| p f.read }
