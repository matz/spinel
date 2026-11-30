# A call of a builtin's name that `include M if cond` or `prepend M if cond`
# brings, where the mixin has not run: the builtin's method answers it, with
# the arguments the call passes, whatever parameters the module's method
# declares. Each shape twice, the condition false (F) and true (T), in a
# class body and in a reopening.
module MH; def hash(x = 1) = 7; end
class HF; include MH if ARGV.size > 3; end
class HT; include MH if ARGV.empty?; end
p HF.new.hash.is_a?(Integer), HT.new.hash
module MI; def inspect(*a) = "mi"; end
class IF; end
class IF; include MI; end if ARGV.size > 3
class IT; prepend MI if ARGV.empty?; end
p IF.new.inspect.start_with?("#<IF"), IT.new.inspect
module MG; def instance_variable_get(a, b) = :mg; end
class GF; def initialize = @a = 3; include MG if ARGV.size > 3; end
p GF.new.instance_variable_get(:@a)
module MC; def <=>(*a) = :mc; def !=(*a) = :mn; end
class CF; prepend MC if ARGV.size > 3; end
class CT; include MC if ARGV.empty?; end
c = CF.new
p(c <=> c, c != 1, CT.new <=> 1, CT.new != 1)
module MO; def object_id(x = 1) = :mo; def itself(y = 0) = :mi; def frozen?(*a) = :mf; end
class OF; include MO if ARGV.size > 3; end
o = OF.new
p o.object_id.is_a?(Integer), o.itself.equal?(o), o.frozen?
module MD; def dup(*a, **k) = :md; def ===(*a) = :me; end
class DP; end
class DF < DP; include MD if ARGV.size > 3; end
p DF.new.dup.class, DF.new === 1, (DF === DF.new)

# send, __send__ and public_send: the builtin's names the call by its first
# argument and passes the rest on, its keywords and its block too
module MS; def send(*a) = :ms; def __send__(n) = :mu; def public_send(*a) = :mp; end
class SB; def x(v = 1) = v; def kx(k: 0) = k; private def pv = :pv; end
class SF < SB; include MS if ARGV.size > 3; end
class ST < SB; include MS if ARGV.empty?; end
s = SF.new
p s.send(:class), s.send(:x, 2), s.send(:kx, k: 3), s.send(:pv), s.send(:tap) { }.class
p s.__send__(:x, 4), s.public_send(:x, 5), (s.public_send(:pv) rescue $!.class)
p ST.new.send(:x, 2), ST.new.__send__(:x), ST.new.public_send(:pv)
module MP; def send(n) = :mp; end
class PF; def x(v = 1) = v; prepend MP if ARGV.size > 3; end
p PF.new.send(:x, 6), [PF.new].map { |q| q.send(:class) }
