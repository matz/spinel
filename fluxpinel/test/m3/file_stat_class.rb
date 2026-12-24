# File::Stat: the class of what File.stat, lstat and IO#stat answer
def t = p((yield rescue [$!.class, $!.message.sub(/ @ .*/, "")]))
path = __FILE__
s = File.stat(path)
t { [File::Stat, File::Stat.name, File::Stat.class, File::Stat.superclass, File::Stat.ancestors.first(2), File::Stat.include?(Comparable)] }
t { [s.class, s.instance_of?(File::Stat), s.is_a?(Comparable), s.is_a?(IO), File::Stat === s, IO === s, File === s] }
t { [File.lstat(path).class, File.open(path) { |f| [f.class, f.stat.class, f.lstat.class] }] }
class PathLike
  def initialize(s) = @s = s
  def to_path = @s
end
t { [File::Stat.new(path).size == s.size, File::Stat.new(path).class, File::Stat.new(PathLike.new(path)).size == s.size, File::Stat.new("/").directory?] }
t { File::Stat.new }
t { File::Stat.new(path, 1) }
t { File::Stat.new(nil) }
t { File::Stat.new("/nope/nope") }
t { [s <=> s, s == File.stat(path), s <=> 5, s.between?(s, s), s.clamp(s, s).equal?(s)] }
t { %i[size mode ftype <=> writable? between? clamp read gets close each path to_io eof? puts].map { |m| s.respond_to?(m) } }
%i[read close path each eof? fileno].each { |m| t { s.send(m) } }
case s
when IO then p :io
when File::Stat then p :stat
end
t { [File.const_get(:Stat), Object.const_get("File::Stat"), File.constants.include?(:Stat)] }
t { [File::Stat.instance_method(:size).class, File::Stat.method_defined?(:read), s.method(:size).call == s.size] }
t { [s.ftype, File.stat("/").ftype, File.stat("/dev/null").ftype, File.stat("/dev/null").size?] }
p Process.constants.include?(:Status), Thread.constants.include?(:Mutex)
