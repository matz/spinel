# A top-level def run on another object: a bare name it does not define
# raises NameError naming that object, binding.local_variable_get reads the
# def's own local, and __method__ answers as on main.
def tq = yield rescue [$!.class, $!.message.gsub(/0x\h+/, "")]
class K; end
public def pv(x) = (undefined_thing; :ran)
public def pl(x) = [binding.local_variable_get(:x), self.class]
public def pm(x) = [__method__, x]
p tq { K.new.pv(1) }, tq { 3.pv(2) }, tq { pv(3) }
p tq { [K.new, 4].map { |o| o.pv(5) } }
p tq { K.new.pl(6) }, tq { 7.pl(8) }, tq { pl(9) }
p tq { K.new.pm(10) }, tq { 11.pm(12) }, tq { pm(13) }
