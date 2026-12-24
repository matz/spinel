# The errno of a failed File, Dir or IO call on a path decides the exception
# class and its message: most were Errno::ENOENT, some a RuntimeError.
require "tmpdir"
def t(n)
  print n, " "
  r = yield
  p(r.is_a?(Integer) || r.nil? || r == true || r == false ? r : r.class)
rescue SystemCallError => e
  puts "#{e.class}: #{e.message.sub(/fd:\d+/, "fd:N")}"
end

Dir.chdir(Dir.mktmpdir) do
  Dir.mkdir("dir"); File.write("file.txt", "x"); File.write("dir/a", "")
  # an own directory, a file, a name below a file, and two that are not there
  %w[dir file.txt file.txt/x nope nope/x].each do |a|
    puts "-- #{a}"
    t(1) { File.write(a, "a") } unless a == "nope" || a == "file.txt"
    t(2) { File.binwrite(a, "a") } unless a == "nope" || a == "file.txt"
    t(3) { File.open(a, "w") {} } unless a == "nope" || a == "file.txt"
    t(4) { File.open(a, "r+") {} }
    t(5) { File.read(a) }
    t(6) { File.binread(a) }
    t(7) { File.new(a).close }
    t(8) { Dir.children(a) }
    t(9) { Dir.entries(a) }
    t(10) { Dir.each_child(a) { } }
    t(11) { Dir.foreach(a) { } }
    t(12) { Dir.new(a) }
    t(13) { Dir.open(a) }
    t(14) { Dir.chdir(a) { 1 } }
    t(15) { Dir.rmdir(a) } unless a == "dir"
    t(16) { Dir.unlink(a) }
    t(17) { File.delete(a) } unless a == "file.txt" || a == "dir"   # (of a directory: EISDIR on Linux, EPERM on macOS)
    t(18) { File.stat(a) }
    t(19) { File.lstat(a) }
    t(20) { File.size(a).class }   # (a directory's size is the file system's)
    t(21) { File.mtime(a) }
    t(22) { File.rename(a, "nodir/z") }
    t(23) { File.truncate(a, 0) }
    t(24) { File.chmod(0755, a) }
    t(25) { File.utime(nil, nil, a) }
    t(26) { File.readlink(a) }
    t(27) { File.realpath(a) } unless a == "file.txt/x"
    t(28) { File.ftype(a) }
    t(29) { Dir.mkdir(a) } unless a == "nope"
    t(30) { File.symlink("q", a) } unless a == "nope"
    t(31) { File.link("file.txt", a) } unless a == "nope"
    t(32) { Dir.empty?(a) }
    t(33) { File.readlines(a) }
    t(34) { File.foreach(a) { } }
    t(35) { IO.sysopen(a) } unless a == "dir" || a == "file.txt"
    t(36) { File.mkfifo(a) } unless a == "nope"
    t(37) { Dir.exist?(a) }
    t(38) { File.atime(a) }
    t(39) { IO.copy_stream("file.txt", a) } unless a == "nope" || a == "file.txt"
    t(40) { IO.copy_stream(a, "out") }
  end
end
