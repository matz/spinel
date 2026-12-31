# A builtin's class method whose name its instances have too (File.read
# beside File#read) on a value that may be the class: the class's own
# answers, called by name, with a splat, and through a send of a name only
# the run time knows, beside a method of the program's that takes any count.
class Reader
  def read(*args) = [:reader, *args]
  def basename(*args) = [:reader_base, *args]
end

path = "class_value_method_instances_share_#{Process.pid}.tmp"
File.write(path, "ab\ncd\n")
begin
  r = [File, 5, Regexp, Reader.new][ARGV.size]
  p r.read(path)
  p r.readlines(path)
  p r.read(path, 2)

  def spread(r, *args) = r.read(*args)
  p spread(r, path), spread(r, path, 2), spread(Reader.new, 1, 2, 3, 4, 5)

  def by_name(r, name, *args) = r.__send__(name, *args)
  p by_name(File, :read, path), by_name(File, :readlines, path)
  p by_name(File, :basename, "/a/b.rb"), by_name(File, :basename, "/a/b.rb", ".rb")
  p by_name(Regexp, :escape, "a.b"), by_name(Reader.new, :basename, 1, 2, 3, 4, 5)

  # the class alone, known when compiling
  def only_file(f, *args) = f.basename(*args)
  p only_file(File, "/a/c.rb"), only_file(File, "/a/c.rb", ".rb")

  begin
    [File, 5][ARGV.size + 1].read(path)
  rescue NoMethodError
    p :no_read
  end
ensure
  File.delete(path)
end
