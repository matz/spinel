# A block that is copied for each class holds a call of its own: the copy's
# receiver may still be the one class it was, however many have the name.
class M1; def self.map = [:m1, yield(1)]; end
class M2; def self.map = [:m2, yield(2)]; end
class M3; def self.map = [:m3, yield(3)]; end
class M4; def self.map = [:m4, yield(4)]; end
class M5; def self.map = [:m5, yield(5)]; end
class M6; def self.map = [:m6, yield(6)]; end
class M7; def self.map = [:m7, yield(7)]; end
class M8; def self.map = [:m8, yield(8)]; end
class M9; def self.map = [:m9, yield(9)]; end
p [M1, M2, M3, M4, M5, M6, M7, M8, M9].size

def outer(t)
  s = ARGV.size > 5 ? [1] : M3
  t.map { |x| s.map { |y| [x, y] } }
end
def array_or_class(array) = array ? [7, 8] : M2
p outer(array_or_class(true))
p outer(array_or_class(false))

# defined? asks for the method, and answers so for either.
def asked(t, &b) = [defined?(t.map(&b)), defined?((t.map(&b)))]
p asked([3, 4]) { |x| x }
p asked(M1) { |x| x }
