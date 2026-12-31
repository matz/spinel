# puts, print, p, pp, printf and putc convert a `&` argument after their arguments run and ahead of the write: a
# value that is no Proc and has no to_proc raises TypeError and prints nothing; nil and a Proc print.
def e = (r = yield; puts "=> #{r.inspect}") rescue puts("#{$!.class}: #{$!.message}")
def arg(x) = (puts "arg #{x}"; x)

bad = 5
str = "s"
none = nil
ok = proc { 1 }
n = 3
e { puts("q", &bad) }
e { puts("q#{n}", &bad) }
e { puts(&bad) }
e { puts(1, 2, &bad) }
e { puts(arg(1), &bad) }
e { print("a", "b#{n}", &str) }
e { p("q#{n}", &str) }
e { pp(n, &str) }
e { p(&str) }
e { printf("%d\n", n, &str) }
e { putc(65, &bad) }
e { printf("%d\n", n, &none) }
e { puts("q#{n}", &none) }
e { puts("q#{n}", &ok) }

def line(b, n) = puts("m#{n}", &b)
def bare(b) = puts(&b)
def pick(b, n)
  if n > 1
    print("a#{n}\n", &b)
  else
    p(arg(n), &b)
  end
end
e { line(5, 1) }
e { line(nil, 1) }
e { line(proc { }, 1) }
e { bare("s") }
e { bare(nil) }
e { pick(5, 1) }
e { pick(5, 2) }
e { pick(nil, 1) }
e { pick(nil, 2) }

begin
  puts("st#{n}", &bad)
  puts "no"
rescue TypeError
  puts $!.message
end
begin
  x = puts("st#{n}", &bad)
  p x
rescue TypeError
  puts $!.message
end
puts("end#{n}", &none)
x = p(n, &none)
p x + 1

# an argument that raises, or a splat's to_a, runs ahead of the check
def divided(b, d)
  puts(1 / d, &b)
rescue ZeroDivisionError, TypeError => e
  puts e.class
end
divided(5, 0)
divided(nil, 0)
begin
  print("a", 1 % [0].first, &[5].first)
rescue ZeroDivisionError, TypeError => e
  puts e.class
end
class Listed
  def initialize(v) = @v = v
  def to_a = (puts "to_a"; @v)
end
bad = 5
[Listed.new([1, 2])].each do |l|
  puts(*l, &bad)
rescue TypeError => e
  puts e.message
end
[Listed.new([1]), nil, [3]].each do |l|
  p(*l, &bad)
rescue TypeError => e
  puts e.message
end

# an argument run ahead of the check is not run again
def counted(i)
  puts "counted"
  i
end
def letter(b) = print(counted(65).chr, &b)
letter(nil)
puts

# a splat beside a block argument only the run time knows
def spread(l, b)
  puts(*l, &b)
  p(*l, &b)
rescue TypeError => e
  puts e.message
end
def literal(b)
  print("a", *Listed.new([7, 8]), &b)
  puts
rescue TypeError => e
  puts e.message
end
def pairs(b)
  puts(a: 1, &b)
rescue TypeError => e
  puts e.message
end
[nil, 5, "s"].each do |b|
  [Listed.new([1, 2]), [3, 4], nil, 6].each { |l| spread(l, b) }
  literal(b)
  pairs(b)
end

# the same order where the value is used, and for another builtin's block
def tries
  yield
rescue ZeroDivisionError, TypeError => e
  puts e.message
end
[nil, 5].each do |b|
  [0, 1].each do |d|
    tries { x = p(1 / d, &b); p [x] }
    tries { p "abc".index("b", 1 / d, &b) }
    tries { p [1, 2].first(1 / d, &bad) }
  end
end
