# A read of a class variable that may be unset raises where Ruby reads it:
# the operands ahead of it run, and the call is not made.
def s(x) = (puts(x); x)
def f(*a) = puts("f")

class C
  @@y = "utf-8" if ARGV.size > 5
  def self.t(n, path)
    case n
    when 1 then File.open(path, "w", encoding: @@y) { }
    when 2 then f(s("a"), @@y, s("b"))
    when 3 then f(s("a"), [@@y], s("b"))
    when 4 then f(s("a"), {k: @@y}, s("b"))
    when 5 then f(s("a"), "x#{@@y}", s("b"))
    when 6 then f(s("a"), (1..@@y.size), s("b"))
    when 7 then p s("A").sub(s("B"), @@y)
    end
  end
end

path = "cvar_unset_read_order_#{Process.pid}.txt"
File.write(path, "data")
(1..7).each do |n|
  begin
    C.t(n, path)
  rescue NameError => e
    puts "NameError #{e.name}"
  end
end
p File.read(path)
File.delete(path)

# A read whose value is dropped is not run, and puts and print read their
# arguments before they write.
class D
  @@z = 1 if ARGV.size > 5
  def self.dropped(x)
    @@z
    (@@z)
    @@z if x
    x ? @@z : 0
    {a: @@z}
    begin
      @@z
    ensure
      @@z
    end
    x && @@z
    2
  end
  def self.out(n)
    case n
    when 1 then puts s(1), @@z
    when 2 then print 1, @@z
    when 3 then puts s(1), [@@z]
    when 4 then puts "a", @@z || 2
    end
  end
end
p D.dropped(true)
(1..4).each do |n|
  D.out(n)
rescue NameError => e
  puts "NameError #{e.name}"
end

# ...a String is dropped the same way, and the value of a begin that rescues,
# of a rescue clause and of a rescue modifier is read even when unused.
class E
  @@w = "w" if ARGV.size > 5
  def self.dropped
    {a: @@w}
    1 && @@w
    (@@w..)
    begin; @@w; 1; rescue; 2; end
    3
  end
  def self.read(n)
    case n
    when 1 then @@w rescue print("r ")
    when 2 then begin; {a: @@w}; rescue NameError; print "r "; end
    when 3 then begin; raise "x"; rescue; @@w; end
    end
    n
  end
end
p E.dropped
(1..3).each do |n|
  p E.read(n)
rescue NameError => e
  puts "NameError #{e.name}"
end
