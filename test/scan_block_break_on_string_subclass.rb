# scan with a block that breaks, on a parameter that holds a String subclass and
# (in code that never runs) a plain String, while a program class defines scan:
# the boxed scan answers its receiver boxed, as the call's slot is. The bytes
# were assigned to the boxed slot and the C did not build.
class Sub < String
end
class Own < String
  def scan(pattern) = nil
end
def walk(s) = s.scan(/./) { break :early }
walk("") if ARGV.size > 99
p walk(Sub.new("g"))
p walk(Sub.new(""))
def count(s) = (n = 0; s.scan(/./) { n += 1 }; n)
count("") if ARGV.size > 99
p count(Sub.new("abc"))
