# The predicates of File and FileTest take an open IO, and a path with a NUL raises
require "tempfile"
require "tmpdir"
class Pt; def initialize(p) = @p = p; def to_path = @p; end
class Io; def initialize(i) = @i = i; def to_io = @i; end
def try
  yield
rescue ArgumentError, TypeError, IOError, SystemCallError => e
  "#{e.class}: #{e.message.sub($dir, "D")}"
end
Dir.mktmpdir do |dir|
  $dir = dir
  f = "#{dir}/f"
  File.write(f, "abc")
  File.write("#{dir}/z", "")
  Dir.mkdir("#{dir}/d")
  File.symlink(f, "#{dir}/l")
  File.chmod(0644, f)
  File.chmod(01755, "#{dir}/d")
  closed = File.open(f)
  closed.close
  args = { io: File.open(f), dir: File.open("#{dir}/d"), pipe: IO.pipe[0], closed: closed, str: f, no: "#{dir}/no", link: "#{dir}/l",
           nul: "#{f}\0", mid: "a\0b", pt: Pt.new(f), ptnul: Pt.new("#{f}\0"), toio: Io.new(File.open(f)), nil: nil, int: 5, empty: "", zero: "#{dir}/z", ddir: Dir.new("#{dir}/d") }
  preds = %i[exist? file? directory? readable? writable? executable? size? size zero? empty? symlink? pipe? socket? blockdev? chardev? owned?
             readable_real? writable_real? executable_real? world_readable? world_writable? setuid? setgid? sticky?]
  preds.each do |m|
    a = args.map { |n, x| "#{n}=#{m.start_with?("size") && %i[dir ddir].include?(n) ? File.send(m, x).class : try { File.send(m, x).inspect }}" }
    puts "#{m} #{a.join(" ")}"
    b = args.map { |n, x| "#{n}=#{m.start_with?("size") && %i[dir ddir].include?(n) ? FileTest.send(m, x).class : try { FileTest.send(m, x).inspect }}" }
    p a == b
  end
  args.each { |n, x| puts "#{n} #{try { File.identical?(x, f) }} #{try { FileTest.identical?(f, x) }}" }
  p File.grpowned?(f) == FileTest.grpowned?(f)
  %i[basename dirname extname split expand_path absolute_path path realpath readlink stat lstat ftype mtime read readlines binread open new unlink delete mkfifo].each do |m|
    puts "#{m} #{try { File.send(m, "#{f}\0") }}"
  end
  puts try { File.rename(f, "a\0") }, try { File.symlink("a\0", "q") }, try { File.link(f, "a\0") }, try { File.write("a\0", "x") }, try { File.chmod(0600, "#{f}\0") }
  puts try { File.truncate("#{f}\0", 0) }, try { File.utime(0, 0, "#{f}\0") }, try { File.join("a", "b\0") }, try { File.fnmatch("a\0", "a") }
  %i[exist? empty? children entries open mkdir rmdir chdir glob].each { |m| puts "Dir.#{m} #{try { Dir.send(m, "#{dir}/d\0") }}" }
  puts try { load("#{f}\0") }
  p File.exist?(f), File.size(f), File.basename(args[:io]), File.read(args[:io]), File.split("/a/b.rb"), File.split("x"), File.split("/")
end
p FileTest.class, FileTest.exist?("/"), FileTest.respond_to?(:size?)
