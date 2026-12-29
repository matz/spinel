# spinel: int64
# IO#advise and IO#fcntl convert their arguments as CRuby does, on a typed IO,
# on one held in a mixed value, and through a splat.
def t(label)
  r = begin; yield; rescue StandardError, NotImplementedError => e; "#{e.class}: #{e.message}"; end
  puts "#{label}: #{r.inspect}"
end
class Loud
  def initialize(n) = @n = n
  def to_int = (puts("to_int #{@n}"); @n)
end
class Str
  def to_str = "xyz"
end

f = File.open(__FILE__)
t("nil offset") { f.advise(:normal, nil) }
t("nil length") { f.advise(:normal, 0, nil) }
t("floats") { f.advise(:random, 1.5, 2.5) }
t("order") { f.advise(:willneed, Loud.new(0), Loud.new(1)) }
t("unknown") { f.advise(:bogus) }
t("unknown first") { f.advise(:bogus, Loud.new(0)) }
t("String") { f.advise("normal") }
t("nil advice") { f.advise(nil) }

t("getfd") { f.fcntl(1) }
t("nil") { f.fcntl(1, nil) }
t("true") { f.fcntl(2, true); f.fcntl(1) }
t("false") { f.fcntl(2, false); f.fcntl(1) }
t("set") { f.fcntl(2, 1); f.fcntl(1) }
t("set nil") { f.fcntl(2, nil); f.fcntl(1) }
t("Float") { f.fcntl(2, 1.9); f.fcntl(1) }
t("to_int") { f.fcntl(Loud.new(1), Loud.new(0)) }
t("frozen String") { f.fcntl(1, "abcd") }
t("to_str") { f.fcntl(1, Str.new) }
t("Object") { f.fcntl(1, Object.new) }
t("Symbol") { f.fcntl(1, :a) }
t("nil command") { f.fcntl(nil) }
t("big command") { f.fcntl(2**40) }
t("big argument") { f.fcntl(1, 2**70) }
t("no such command") { f.fcntl(9999) rescue $!.message[/@ \w+/] }
t("buffer") { s = +"abcd"; [f.fcntl(1, s), s.bytes] }
t("short buffer") { s = +""; [f.fcntl(1, s), s.bytes] }
t("long buffer") { s = "q" * 300; [f.fcntl(1, s), s.bytesize, s.bytes.last(2)] }

x = [f, 1][ARGV.size]
t("boxed nil offset") { x.advise(:normal, nil, nil) }
t("boxed order") { x.advise(:willneed, Loud.new(0), Loud.new(1)) }
t("boxed unknown") { x.advise(:bogus) }
t("boxed String") { x.advise("normal") }
a = [:normal, "normal"][ARGV.size]
t("boxed advice") { x.advise(a) }
t("boxed true") { x.fcntl(2, true); x.fcntl(1) }
t("boxed false") { x.fcntl(2, false); x.fcntl(1) }
t("boxed Integer") { x.fcntl(2, 1); x.fcntl(1) }
t("boxed nil") { x.fcntl(2, nil); x.fcntl(1) }
t("boxed frozen String") { x.fcntl(1, "abcd") }
t("boxed buffer") { s = +"abcd"; [x.fcntl(1, s), s.bytes] }

f.close
t("closed fcntl") { f.fcntl(1) }
t("closed, frozen String") { f.fcntl(1, "a") }
t("closed advise") { f.advise(:normal) }
t("closed, unknown advice") { f.advise(:bogus) }
# (the last byte of a String that is long enough is CRuby's guard, written over)
f = File.open(__FILE__)
s = +"abcdefghijklmnop"
t("long String") { f.fcntl(3, s); s }
s = +"q" * 300
t("long String refused") { f.fcntl(9999, s) rescue s[-3..] }
