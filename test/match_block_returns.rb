# A match block that returns from its method on every path has no value of its own.
def f1(s) = s.match(/b/) { |m| return m[0] * 3 }
p f1("abc"), f1("xyz")
def f2(s)
  s.match(/b/) { |m| return m[0] * 3 }
  :none
end
p f2("abc"), f2("xyz")
def f3(s)
  r = s.match(/b/) { |m| return 1 if m[0] == "x"; 5 }
  r
end
p f3("abc"), f3("q")
def f4(s) = /b/.match(s) { |m| return m }
p f4("abc"), f4("q")
def f5(s) = s.match(Regexp.new("b")) { |m| return [m[0]] }
p f5("abc"), f5("q")
def f6(s) = s.match(/b/) { |m| m[0] * 3 }
p f6("abc"), f6("q")
def f7(s) = s.match(/b/) { |m| raise "no" }
p f7("q"), (f7("abc") rescue $!.message)
def f8(s)
  s.match(/b/) do |m|
    break m.begin(0)
  end
end
p f8("abc"), f8("q")
