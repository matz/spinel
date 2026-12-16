# A method the program adds to Class or Module, called on a builtin a
# constant path names (Errno::ENOENT) or on a builtin module (Errno,
# Process): self is that class or module.
class Class
  def tag = "class #{name}"
  def twice(x) = x * 2
  def kind = [name, superclass, self == Errno::ENOENT, ancestors.include?(StandardError)]
end
class Module
  def mtag = "module #{name}"
end
p String.tag, Errno::ENOENT.tag, Errno::EACCES.twice(4)
p Process::Status.tag
p Errno.mtag, Process.mtag, Comparable.mtag
p Errno::ENOENT.mtag, IO::WaitReadable.mtag, Errno::EPIPE.kind, Errno::ENOENT.kind
e = Errno::ENOENT
p e.tag, e.mtag
p Float::INFINITY.class.tag, ::String.tag
p Errno::ENOENT.new.class.tag
class Class
  def describe(prefix = "<", suffix: ">") = "#{prefix}#{name}#{suffix}"
  def each_part = name.split("::").each { |s| yield s }
end
p Errno::EEXIST.describe, Errno::EEXIST.describe("[", suffix: "]"), Errno.respond_to?(:mtag), Errno::ENOENT.respond_to?(:tag)
def name_of(k) = k.tag
p name_of(Errno::EINVAL), name_of(Integer)
Errno::ENOENT.tag
p [Errno::ENOENT, Errno::EPIPE].map { |k| k.twice(2) }
