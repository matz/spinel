# A send by a run-time name hands its keywords to a method that takes them, whatever its raise, puts or p arm makes of them.
class Ed
  def word(key, arg: 1) = print("word #{key} #{arg}\n")
  def fail2(key, arg:) = print("fail2 #{key} #{arg}\n")
  def go(sym, key, count)
    r = send(sym, key, arg: count)
    r.nil? ? 0 : 1
  end
  def two(sym, a, b, **o) = __send__(sym, a, b, **o)
  def three(a, b, k: 0) = print("three #{a} #{b} #{k}\n")
end
e = Ed.new
e.go(:word, "a", 2)
e.go("fail2", "a", 2)
%i[raise fail].each do |m|
  e.go(m, "boom", 2)
rescue TypeError => x
  print m, " ", x.class, "\n"
end
e.two(:three, 1, 2, k: 3)
e.two(:three, 1, 2)
puts k: 1
p k: 1
print({ a: 1 }, "\n")
begin
  raise ArgumentError, "m", k: 1
rescue TypeError => x
  print x.class, "\n"
end

class Ed2
  def word(key, arg: 1) = print("word #{key} #{arg}\n")
  def line(key) = print("line #{key}\n")
  def rest(key, **kw) = print("rest #{key} #{kw}\n")
  def go(sym, key, count) = send(sym, key, arg: count)
  def one(sym, count) = send(sym, arg: count)
  def only(arg: 1) = print("only #{arg}\n")
end
e = Ed2.new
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
