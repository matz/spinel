# An Array or a String that may be nil, whose Method for [] is called with
# two arguments: the slice, as the call on the value itself answers.
ia = [10, 20, 30, 40]
ia = (ia if ARGV.size < 100)
p ia.method(:[]).call(1)
p ia.method(:[]).call(1..2)
p ia.method(:[]).call(1, 2)
s = "hello"
s = (s if ARGV.size < 100)
p s.method(:[]).call(1, 3)
m = ia.method(:[])
p m.call(-2, 5)
p m.(0, 0)
p m[3, 1]
begin; m.call(1, 2, 3); rescue ArgumentError => e; p e.message; end
