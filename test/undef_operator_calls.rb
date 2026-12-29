# A call written as an operator, or of a name every object answers, after the
# class has undefined the method: NoMethodError, not the old definition's
# answer nor Object's.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue NoMethodError => e
  puts "#{l}: #{e.message}"
end

class K
  def ==(o) = :own
  def !() = :own
  def hash = 5
  def eql?(o) = :own
end
def same(a) = a == 1
def nay(a) = !a
def mk(n) = n > 0 ? K.new : nil

t("before ==") { K.new == 1 }
t("before !") { !K.new }
t("before method") { [same(K.new), nay(K.new)] }
t("before include?") { [K.new].include?(1) }

class K
  undef ==
  undef_method :!
  undef hash, eql?
end

t("==") { K.new == 1 }
t("!=") { K.new != 1 }
t("!") { !K.new }
t("hash") { K.new.hash }
t("eql?") { K.new.eql?(1) }
t("if") { if K.new == 1 then 1 else 2 end }
t("unless") { K.new != 1 ? 1 : 2 }
t("method ==") { same(K.new) }
t("method !") { nay(K.new) }
t("boxed ==") { [K.new, 1][0] == 1 }
t("nil ==") { [mk(0) == 1, mk(0) == nil, mk(0) != 1, mk(0) != nil, !mk(0)] }
t("nil or K ==") { mk(1) == 1 }
t("nil or K !=") { mk(1) != 1 }

# Object's own, with no definition of the class's
class N
  undef ==, <=>, !, hash, frozen?, dup, is_a?, then
end
t("N ==") { N.new == 1 }
t("N <=>") { N.new <=> 1 }
t("N !") { !N.new }
t("N hash") { N.new.hash }
t("N frozen?") { N.new.frozen? }
t("N dup") { N.new.dup }
t("N is_a?") { N.new.is_a?(N) }
t("N then") { N.new.then { 1 } }

# a class below it that has the name again
class L < K
  def ==(o) = :below
end
t("L ==") { L.new == 1 }
t("L in a method") { same(L.new) }

# a method_missing takes the call, and nil keeps its own
class M
  undef ==, to_s, hash
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(n, p = false) = true
end
def mm(n) = n > 0 ? M.new : nil
t("M ==") { [mm(1) == 1, mm(0) == 1, mm(0) == nil] }
t("M !=") { [mm(1) != 1, mm(0) != 1, mm(0) != nil] }
t("M to_s") { [mm(1).to_s, mm(0).to_s] }
t("M hash") { [mm(1).hash, mm(0).hash == nil.hash] }
