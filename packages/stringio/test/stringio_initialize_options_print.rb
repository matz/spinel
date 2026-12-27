# StringIO.allocate then #initialize, the options said twice or against the mode, and print with $_ and $\
require 'stringio'
def t(n); r = yield; puts "#{n}: #{r.inspect}"; rescue ArgumentError, TypeError, NameError, FrozenError, IOError, SystemCallError => e; puts "#{n}: #{e.class}: #{e.message.lines.first.to_s.chomp}"; end
t(1) { StringIO.new(+'', "wb", binmode: true) }
t(2) { StringIO.new(+'', "wt", textmode: true) }
t(3) { StringIO.new(+'', "wb", textmode: false) }
t(4) { StringIO.new(+'', "wt", binmode: false) }
t(5) { StringIO.new(+'', "w", textmode: true, binmode: true) }
t(6) { StringIO.new(+'', File::WRONLY, textmode: true, binmode: true) }
t(7) { StringIO.new(+'', 'w:ISO-8859-1', encoding: 'ISO-8859-1') }
t(8) { StringIO.new(+'', 'w:ISO-8859-1', external_encoding: 'ISO-8859-1') }
t(9) { StringIO.new(+'', 'w:ISO-8859-1:UTF-8', internal_encoding: 'ISO-8859-1') }
t(10) { StringIO.new(+'', 'w', binmode: true).external_encoding }
t(11) { StringIO.new(+'', 'w', binmode: false).external_encoding }
t(12) { StringIO.new(+'', "w", mode: "w") }
t(13) { StringIO.new(+'', "wbt") }
t(14) { StringIO.new(+'', "q") }
t(16) { StringIO.new(+'', "w:UTF-8", encoding: nil).external_encoding }
io = StringIO.new(+'example')
$_ = nil
io.print; p io.string
$_ = "blah"
io.print; p io.string
$\ = 'x'
io = StringIO.new(+'example')
io.print(5, 6, 7, 8); p io.string, io.pos
io.print("s"); p io.string
$\ = nil
class Str; def to_str = +"conv"; end
io = StringIO.allocate
io.send(:initialize, +"example", "r")
p io.closed_write?, io.closed_read?, io.string
io.send(:initialize)
p io.string, io.closed_read?, io.closed_write?
io.send(:initialize, "fro".freeze)
p io.closed_write?
io.send(:initialize, Str.new)
p io.string
s = +"example"
io.send(:initialize, s, IO::WRONLY | IO::TRUNC)
p io.closed_read?, s
io.send(:initialize, +"example", IO::RDWR | IO::APPEND)
io.write("x"); p io.string
t("trunc") { io.send(:initialize, "example".freeze, IO::TRUNC) }
t("r+") { io.send(:initialize, "example".freeze, "r+") }
t("w") { io.send(:initialize, "example".freeze, "w") }
t("obj") { io.send(:initialize, Object.new) }
t("args") { io.send(:initialize, +"a", "r", 3) }
t("kw") { io.send(:initialize, +"abc", mode: "a"); io.write("d"); io.string }
s = +"shared"
io.send(:initialize, s); io.write("SH"); p s
# a subclass's initialize still calls the constructor's forms
class Log < StringIO
  attr_reader :tag
  def initialize(tag) = (super(+"log:", "a"); @tag = tag)
end
l = Log.new("t")
l.print("x", 1)
p l.string, l.tag
# a box
[StringIO.new, 1].each { |v| p v.print("boxed") && 1 if v.is_a?(StringIO) }
