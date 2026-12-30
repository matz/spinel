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
