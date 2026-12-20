# to_a and to_h on a slot that holds nil or a String answer nil's [] and
# {} where it holds nil, and String's NoMethodError where it holds one.
x = nil
p x.to_a
p x.to_h
x = "s" if ARGV.size > 99

y = ARGV.empty? ? "s" : nil
begin
  p y.to_a
rescue NoMethodError => e
  p e.message
end
z = ARGV.empty? ? nil : "t"
p z.to_h

def f(s) = s.to_a
p f(nil)
begin
  f("x")
rescue NoMethodError => e
  p e.message
end

w = nil
p w.to_a.size, w.to_h.empty?, w.to_s
w = +"s" if ARGV.size > 99
