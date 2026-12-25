require "tmpdir"
# A test of an open File asks its descriptor: the path may be another file's by now, or gone
def show(f)
  p [File.exist?(f), File.file?(f), File.directory?(f), File.size(f), File.size?(f), File.zero?(f), File.empty?(f)]
  p [File.chardev?(f), File.pipe?(f), File.socket?(f), File.blockdev?(f), File.mtime(f).class, File.mtime(f) == f.mtime]
end
Dir.mktmpdir do |dir|
  n = File.join(dir, "x.txt")
  File.write(n, "abc")
  f = [File.open(n), 5][ARGV.size]
  show(f)
  File.rename(n, n + "2")
  show(f)
  File.write(n, "longer text")
  show(f)
  File.delete(n)
  File.delete(n + "2")
  show(f)
  p File.basename(f), File.extname(f), File.readable?(f)
  f.close
  %i[exist? file? directory? size size? zero? mtime].each do |m|
    r = begin
      case m
      when :exist? then File.exist?(f)
      when :file? then File.file?(f)
      when :directory? then File.directory?(f)
      when :size then File.size(f)
      when :size? then File.size?(f)
      when :zero? then File.zero?(f)
      else File.mtime(f)
      end
    rescue IOError => e
      e.message
    end
    p [m, r]
  end
  r, w = IO.pipe
  q = [r, 5][ARGV.size]
  p File.exist?(q), File.file?(q), File.size(q)
  w.close
  o = [$stdin, 5][ARGV.size]
  p File.exist?(o)
end

# a File::Stat is no path and no open File, and Dir.exist? asks the descriptor too
Dir.mktmpdir do |dir|
  File.write(File.join(dir, "a"), "abc")
  st = File.stat(File.join(dir, "a"))
  %i[exist? file? directory? size size? zero? empty? mtime atime ctime chardev? pipe? basename].each do |m|
    File.public_send(m, st)
    p m
  rescue TypeError => e
    puts "#{m} #{e.message}"
  end
  p((Dir.exist?(st) rescue $!.class), [st].map { |x| File.exist?(x) rescue $!.class })
  sub = File.join(dir, "d")
  Dir.mkdir(sub)
  d = File.open(sub)
  p Dir.exist?(d), File.directory?(d)
  Dir.rmdir(sub)
  p Dir.exist?(d), File.directory?(d)
  f = File.open(File.join(dir, "a"))
  p Dir.exist?(f), Dir.exist?($stdin)
  f.close
  p((Dir.exist?(f) rescue $!.message))
  o = Dir.new(dir)
  p Dir.exist?(o), File.exist?(o)
end
