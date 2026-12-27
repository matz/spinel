# A reopened builtin exception class's own class methods answer on its
# class value however it is read: the constant held boxed, a rescued
# exception's #class, either kept in an object.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
class IOError; def self.name = "IOE"; def self.tag = :t; end
class Bar < IOError; end
i = (raise IOError, "m" rescue $!)
p Box.new(i.class).v.name
p Box.new(IOError).v.tag
k = [IOError, 1][ARGV.size]
p k.name, k == i.class
b = (raise Bar rescue $!)
p Box.new(b.class).v.tag, b.class.superclass == IOError
p (File.open("/nonexistent/x") rescue $!.class)
