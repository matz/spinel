# puts, p, print, putc, printf and warn sent by a run-time name in a program that assigns $stdout and $stderr.
require "stringio"
class Ed
  def word(key, arg: 1) = print("word #{key} #{arg}\n")
  def line(key) = print("line #{key}\n")
  def rest(key, **kw) = print("rest #{key} #{kw}\n")
  def go(sym, key, count) = send(sym, key, arg: count)
  def one(sym, count) = send(sym, arg: count)
  def only(arg: 1) = print("only #{arg}\n")
end
e = Ed.new
%i[word rest].each { |s| e.go(s, "k", 3) }
begin
  e.go(:line, "k", 3)
rescue ArgumentError => x
  print x.message, "\n"
end
e.one(:only, 4)
e.go(:puts, "k", 3)
e.go(:p, "k", 3)
e.one(:puts, 3)
e.one(:p, 3)
begin
  e.go(:raise, "boom", 3)
rescue TypeError, ArgumentError => x
  print x.class, "\n"
end
old = $stdout
$stdout = StringIO.new
e.go(:word, "in", 5)
e.go(:puts, "in", 5)
s = $stdout.string
$stdout = old
p s

class Ed2
  def go(sym, a, b) = send(sym, a, b)
  def one(sym, a) = send(sym, a)
  def zip(a, b) = print("zip\n")
end
e = Ed2.new
e.go(:zip, 1, 2)
def t(n)
  yield
rescue NoMethodError => x
  STDOUT.puts "#{n}: #{x.message}"
end
t(1) { e.one(:p, 3) }
t(2) { e.one(:puts, 3) }
t(3) { e.one(:print, "3\n") }
t(4) { e.go(:puts, "k", 3) }
t(5) { e.go(:print, "k", "3\n") }
t(6) { e.go(:p, "k", 3) }
t(7) { e.one(:putc, "x") }
t(8) { e.go(:printf, "%d\n", 3) }

class Err
  def write(*a) = a.sum { |s| STDOUT.write("E:", s) }
end
class Ed3
  def one(sym, a) = send(sym, a)
  def go(sym, a, b) = send(sym, a, b)
  def zip(a) = print("zip\n")
end
$stderr = Err.new
e = Ed3.new
e.one(:zip, 1)
e.one(:warn, "x")
e.go(:warn, "x", "y")
