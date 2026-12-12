# A boxed IO's pread, pwrite and seek with no arguments raise CRuby's
# ArgumentError, in a String-valued method and as values of their own.
def fresh
  r, w = IO.pipe
  w.write "ab\ncd\n"
  w.close
  [r, 1][0]
end

def read_at(x)
  x.pread()
rescue ArgumentError => e
  e.message
ensure
  x.close
end
puts read_at(fresh)

def read_at_block(x)
  x.pread() { |*a| }
rescue ArgumentError => e
  e.message
ensure
  x.close
end
puts read_at_block(fresh)

x = fresh
begin
  s = x.pread() + "!"
  puts s
rescue ArgumentError => e
  puts e.message
end
begin
  p x.pwrite()
rescue ArgumentError => e
  puts e.message
end
begin
  p x.seek()
rescue ArgumentError => e
  puts e.message
end
x.close

def not_io(v)
  v.pread()
rescue NoMethodError => e
  e.name
end
p not_io([1, 2][0])
