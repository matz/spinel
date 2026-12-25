# An argument of another class: converted when the call runs, or CRuby's
# TypeError, on a typed receiver and on a boxed one.
require "stringio"

class Pos; def to_int = 2; end
class Str; def to_str = "xyz"; end

def try(name)
  print name, " "
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

def typed = StringIO.new(+"abcd\n")
def boxed = [StringIO.new(+"abcd\n"), 1, nil].first

try("pos float") { x = typed; x.pos = 1.7; x.read }
try("pos float boxed") { x = boxed; x.pos = 1.7; x.read }
try("pos string") { x = typed; x.pos = "1" }
try("pos string boxed") { x = boxed; x.pos = "1" }
try("pos object") { x = typed; x.pos = Object.new }
try("pos to_int") { x = typed; x.pos = Pos.new; x.pos }
try("pos to_int boxed") { x = boxed; x.pos = Pos.new; x.pos }
try("lineno float") { x = boxed; x.lineno = 2.5; x.lineno }
try("lineno symbol") { x = typed; x.lineno = :a }
try("lineno string") { x = boxed; x.lineno = "a" }
try("string integer") { x = typed; x.string = 1 }
try("string integer boxed") { x = boxed; x.string = 1 }
try("string symbol") { x = boxed; x.string = :a }
try("string array") { x = typed; x.string = [1] }
try("string to_str") { x = typed; x.string = Str.new; x.string }
try("string to_str boxed") { x = boxed; x.string = Str.new; x.string }
try("seek string") { typed.seek("1") }
try("seek string boxed") { boxed.seek("1") }
try("seek whence") { typed.seek(1, :SET) }
try("seek whence boxed") { boxed.seek(1, :SET) }
try("truncate") { typed.truncate("a") }
try("new integer") { StringIO.new(1) }
try("new symbol") { StringIO.new(:a) }
