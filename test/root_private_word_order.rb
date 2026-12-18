# The word closes the calls after it, and only as an unconditional top-level statement
def t(l); r = yield; puts "#{l}: #{r.inspect}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message}"; end
t(1) { 1.frozen? }
class Object; private :frozen?; end
t(2) { 2.frozen? }
class Object; private :methods; end if false
t(3) { 1.methods.size > 3 }
class Object; private :hash; end if false
t(4) { 1.hash.class }
class Object; private :itself; end
t(5) { 3.itself }
t(6) { Object.new.itself }
