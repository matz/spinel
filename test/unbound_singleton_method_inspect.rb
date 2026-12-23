module M; def self.ms(a) = a; end
class C; def self.cs(a, b = 1) = a; end
class D < C; end
def clean(s) = s.sub(/ \S+:\d+>/, ">")
puts clean(M.method(:ms).unbind.inspect), clean(M.method(:ms).inspect)
puts clean(C.method(:cs).unbind.inspect), clean(C.method(:cs).inspect)
puts clean(D.method(:cs).unbind.inspect), clean(D.method(:cs).inspect)
puts clean(C.method(:cs).unbind.to_s)
p C.method(:cs).unbind.class, C.method(:cs).unbind.owner
