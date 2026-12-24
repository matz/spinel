# Logger::LogDevice: a device over an IO or a file name, its header, its
# write errors and its rotation; and Logger writing through one.
require "logger"
require "stringio"
require "tmpdir"

dir = Dir.mktmpdir("sp_logdev")
begin
  # an IO: written as is, no header
  io = StringIO.new
  d = Logger::LogDevice.new(io)
  puts d.dev.equal?(io)
  p d.filename
  d.write("raw")
  p io.string
  d.close
  p io.closed?
  d.close # a second close is quiet

  # a name: the file is created with a header, then appended to
  path = File.join(dir, "a.log")
  d = Logger::LogDevice.new(path)
  p d.filename == path
  p d.dev.class
  d.write("one\n")
  d.close
  d = Logger::LogDevice.new(path)
  d.write("two\n")
  d.close
  lines = File.readlines(path)
  p lines.size
  p lines[0].start_with?("# Logfile created on ")
  p lines[0].end_with?(" by #{Logger::ProgName}\n")
  p lines[1..]

  # skip_header
  path2 = File.join(dir, "b.log")
  d = Logger::LogDevice.new(path2, skip_header: true)
  d.write("x\n")
  d.close
  p File.read(path2)

  # a File that exists has its path as filename
  f = File.open(path2, "a")
  d = Logger::LogDevice.new(f)
  p d.filename == path2
  d.close
  p f.closed?

  # writing after close warns, and a reraised class raises
  $stderr = StringIO.new
  d = Logger::LogDevice.new(StringIO.new)
  d.close
  d.write("late")
  warned = $stderr.string
  $stderr = STDERR
  puts warned
  d = Logger::LogDevice.new(StringIO.new, reraise_write_errors: [IOError])
  d.close
  begin
    d.write("late")
  rescue IOError => e
    puts "reraised #{e.class}"
  end

  # reopen: without an argument the same name again, with one the new device
  path3 = File.join(dir, "c.log")
  d = Logger::LogDevice.new(path3, skip_header: true)
  d.write("1\n")
  File.rename(path3, path3 + ".old")
  p d.reopen.equal?(d)
  d.write("2\n")
  io = StringIO.new
  d.reopen(io)
  d.write("3\n")
  p [File.read(path3 + ".old"), File.read(path3), io.string]
  d.close

  # rotation by size: shift_age is how many files are kept
  path4 = File.join(dir, "d.log")
  d = Logger::LogDevice.new(path4, shift_age: 3, shift_size: 20, skip_header: true)
  d.write("line 0 xxxxxxxx\n")
  File.chmod(0o600, path4)
  1.upto(5) { |i| d.write("line #{i} xxxxxxxx\n") }
  d.close
  # the file a rotation starts has the mode of the one it moved away
  p File.stat(path4).mode & 0o777
  p Dir.children(dir).select { |n| n.start_with?("d.log") }.sort
  p Dir.children(dir).select { |n| n.start_with?("d.log") }.sort.map { |n| File.read(File.join(dir, n)) }

  # rotation by period: "everytime" is due at each write
  path5 = File.join(dir, "e.log")
  d = Logger::LogDevice.new(path5, shift_age: "everytime", shift_period_suffix: "%Y", skip_header: true)
  d.write("p1\n")
  d.write("p2\n")
  d.close
  p Dir.children(dir).count { |n| n.start_with?("e.log") } >= 2
  begin
    Logger::LogDevice.new(File.join(dir, "f.log"), shift_age: "yearly")
  rescue ArgumentError => e
    puts e.message
  end

  # Logger through a device
  path6 = File.join(dir, "g.log")
  l = Logger.new(path6, 2, 60)
  l.formatter = proc { |sev, _t, _p, m| "#{sev} #{m}\n" }
  8.times { |i| l.info("message number #{i}") }
  l << "tail\n"
  l.close
  p Dir.children(dir).select { |n| n.start_with?("g.log") }.sort
  p File.readlines(File.join(dir, "g.log")).reject { |x| x.start_with?("# Logfile") }
  l = Logger.new(File::NULL)
  p l.info("nothing")
  p Logger.new(nil).close
  p Logger::VERSION
ensure
  $stderr = STDERR
  Dir.children(dir).each { |n| File.delete(File.join(dir, n)) }
  Dir.rmdir(dir)
end
