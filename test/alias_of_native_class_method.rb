# An alias, in a subclass of StringIO or StringScanner, of a method the class
# has of its own: it binds that method whatever the subclass or one of its own
# defines under the name later.
require "stringio"
require "strscan"

class Buffer < StringIO
  alias_method :append, :write
  alias add <<
  alias len size
  alias take read
  alias line gets
  alias_method :clear_to, :truncate
end

class Shouting < Buffer
  alias_method :plain_append, :write
  def write(*parts) = super(*parts.map(&:upcase))
  def read(*) = "overridden"
  alias original_take take
end

class Plain
  def append(x) = 1
end

class Scanner < StringScanner
  alias_method :accept, :scan
  alias_method :finished?, :eos?
end

b = Buffer.new
p b.append("a", "b"), b.append("c"), b.append("d")
b.add("e").add("f")
p b.len, b.string, b.respond_to?(:append)
b.rewind
p b.take(2), b.line, b.take, b.line
b.clear_to(1)
p b.string
x = [b, Plain.new][ARGV.size]
p x.append("g"), [x].map { |y| y.append("h") }
begin
  b.len(1)
rescue ArgumentError => e
  p e.message
end

s = Shouting.new(+"xyz")
p s.read, s.take, s.original_take
p s.write("ab", "c"), s.append("d"), s.plain_append("e", "f"), s.string
sc = Scanner.new("ab 12")
p sc.accept(/\w+/), sc.finished?, sc.accept(/\s*\d+/), sc.finished?
