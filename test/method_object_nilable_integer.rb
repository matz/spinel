# A Method taken on an Integer that is nil at run time, `"a".rindex("/")`:
# the bind raised TypeError for a method nil answers.
def t; yield; rescue NameError, TypeError, NotImplementedError => e; puts "#{e.class}: #{e.message}"; end
v = "a".rindex("/")
t { p v.method(:class).call }
t { p v.method(:nil?).call }
t { p v.method(:to_s).call }
t { p v.method(:inspect).call }
t { p v.method(:to_a).call }
t { p v.method(:==).call(nil) }
t { p v.method(:+).call(1) }
t { p v.method(:is_a?).call(NilClass) }
t { m = v.method(:class); p m.call }
t { p v.method(:class).unbind.class }
t { p v.method(:class).owner }
w = "a/".index("/")
t { p w.method(:class).call }
t { p w.method(:+).call(1) }
t { p w.method(:to_s).call }
a = [1, 2].index(5)
t { p a.method(:class).call, a.method(:nil?).call }
f = [1.5].find { |z| z > 3 }
t { p f.method(:class).call, f.method(:nil?).call }
s = ["a"].find { |z| z == "q" }
t { p s.method(:class).call, s.method(:nil?).call, s.method(:to_s).call }
y = [:a].find { |z| z == :q }
t { p y.method(:class).call, y.method(:nil?).call }
