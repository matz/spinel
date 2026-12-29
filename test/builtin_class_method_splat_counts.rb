# A splat into a class method of a builtin that takes a few arguments: one it inherits (File.sysopen is IO's), one of
# FileTest, and Warning.warn, written on the constant, on a parameter and by a send whose receiver may be an object with
# a method of the name
def on_const(*a) = [File.realdirpath(*a), File.readable_real?(*a), File.sysopen(*a).class, FileTest.exist?(*a), FileTest.size?(*a).class]
p on_const("/")

def rdp(k, *a) = k.realdirpath(*a)
def sop(k, *a) = k.sysopen(*a)
def exi(k, *a) = k.exist?(*a)
p rdp(File, "/"), sop(File, "/dev/null").class, sop(IO, "/dev/null").class
p exi(File, "/"), exi(FileTest, "/no/such/file"), exi(Dir, "/")
[[], ["/", "/", 3]].each do |a|
  rdp(File, *a)
rescue ArgumentError => e
  puts e.message
end
begin
  FileTest.identical?(*["/"])
rescue ArgumentError => e
  puts e.message
end

def lines(*a, &b) = File.foreach(*a, &b)
File.write("splat_counts.tmp", "one\ntwo\n")
lines("splat_counts.tmp") { |l| puts l }
File.delete("splat_counts.tmp")

class Own
  def warn(s) = "own #{s}"
  def realdirpath(*a) = "own path #{a}"
  def sysopen(*a) = "own open #{a}"
end
def snd(x, m, *a) = x.public_send(m, *a)
def cap(x) = x.method(:realdirpath)
p snd(Own.new, :warn, "a"), snd(Own.new, :realdirpath, 1, 2), snd(Own.new, :sysopen)
p snd(Warning, :warn, "")
p snd(File, :realdirpath, "/"), snd(File, :sysopen, "/dev/null").class
p cap(Own.new).call(3), cap(File).call("/")
begin
  snd(Warning, :warn)
rescue ArgumentError => e
  puts e.message
end
