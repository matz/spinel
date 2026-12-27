# A builtin module's or class's own method called on a value that may be the
# module or something else, with the arguments spread from an Array: by the
# name written out, and by a name read at run time through send, __send__ and
# public_send (Kernel.sprintf and Math.sqrt are public singleton methods).
def direct(o, *a) = o.sqrt(*a)
def call(o, m, *a) = o.public_send(m, *a)
def snd(o, m, *a) = o.__send__(m, *a)
def sn2(o, m, *a) = o.send(m, *a)

p direct([Math, 1][ARGV.size], 4.0)
p call([Kernel, 1][ARGV.size], :sprintf, "v%s", 1)
p call([Kernel, 1][ARGV.size], :format, "%d-%d", 2, 3)
p call([Math, 1][ARGV.size], :sqrt, 4.0)
p call([Math, 1][ARGV.size], :hypot, 3.0, 4.0)
p snd([Math, 1][ARGV.size], :log, 8, 2)
p sn2([Integer, 1][ARGV.size], :sqrt, 17)
p call([File, 1][ARGV.size], :basename, "/a/b.rb", ".rb")
p call([Regexp, 1][ARGV.size], :escape, "a.b")
begin
  direct([1, Math][ARGV.size], 4.0)
rescue NoMethodError => e
  p e.message
end
begin
  call([1, Math][ARGV.size], :sqrt, 4.0)
rescue NoMethodError => e
  p e.message
end
begin
  call([Math, 1][ARGV.size], :sqrt)
rescue ArgumentError => e
  p e.message
end
