# A call of a top-level def that may run before or after the def, on an
# object whose class answers other names by method_missing, runs the def
# once a word makes it public: a history of one def runs that def, on the
# receiver (an instance, a subclass's, an includer of a module's hook), and
# so does a public_send of it.
class MM; def method_missing(n, *a) = [:mm, n, a]; end
class Sub < MM; end
module Ghost; def method_missing(n, *a) = [:gh, n, a]; end
class GG; include Ghost; end
def go = [MM.new.pv(5), Sub.new.pv(6), GG.new.pv(7), MM.new.public_send(:pv, 8)]
def tq = yield rescue $!.class
p tq { go } if ARGV.size > 0
def pv(x) = [:pv, self.class, x]
p tq { go } if ARGV.size > 0
public :pv
p go
p MM.new.pv(9) { 1 }
