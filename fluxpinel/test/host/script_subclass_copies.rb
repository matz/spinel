# An object of a script's class under Array or Hash that compiled code takes as
# a copy, and one under String, which it takes as it is (docs/design.md, section
# 5.1). The answers are those of CRuby, but for the NotImplementedError ones: the
# copy has no class of the script, so a method that can keep it or hand it on is
# an error, and so is one that calls a method that the class has.

Thread.report_on_exception = false
class Stack < Array; def top = last; end
class Conf < Hash; def top = 1; end
def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
def k(v) = [v.class, v]
r = -> { Stack.new([1, 2]) }
t("o_list") { k FxCopies.o_list(r.())[0] }
t("o_hash") { k FxCopies.o_hash(r.())[:a] }
t("o_ivar") { FxCopies.o_ivar(r.()); k FxCopies.o_ivar_get }
t("o_cvar") { FxCopies.o_cvar(r.()); k FxCopies.o_cvar_get }
t("o_glob") { FxCopies.o_glob(r.()); k $fx_kept }
t("o_yield") { FxCopies.o_yield(r.()) { |x| k x } }
t("o_proc") { FxCopies.o_proc(r.()).call }
t("o_lam") { k FxCopies.o_lam(r.()).call }
t("o_struct") { k FxCopies.o_struct(r.()).l }
t("o_obj") { k FxCopies.o_obj(r.()).list }
t("o_raise") { begin; FxCopies.o_raise(r.()); rescue FxCopies::Oops => e; k e.what; end }
t("o_thread") { k FxCopies.o_thread(r.()) }
t("o_thread2") { k FxCopies.o_thread2(r.()) }
t("o_fiber") { k FxCopies.o_fiber(r.()) }
t("o_push") { k FxCopies.o_push(r.())[1] }
t("o_dup") { k FxCopies.o_dup(r.()) }
t("o_enum") { FxCopies.o_enum(r.()).to_a }
t("o_blk") { k FxCopies.o_blk(r.())[0] }
t("o_via") { k FxCopies.o_via(r.())[0] }
t("o_via2") { k FxCopies.o_via2(r.())[0] }
t("o_opt") { k FxCopies.o_opt(r.())[0] }
t("o_kw") { k FxCopies.o_kw(a: r.())[0] }
%i[i_size i_each i_map i_local i_via i_plus i_rplus i_eq i_req i_str i_cond i_if i_blk i_blk2 i_splat i_while i_ewi i_slice i_to_a i_for i_opt].each { |m|
  t(m) { k FxCopies.send(m, r.()) }
}
t("o_rest") { k FxCopies.o_rest(r.()) }
t("i_rest") { FxCopies.i_rest(1, 2, 3) }
t("i_kw") { FxCopies.i_kw(a: r.()) }
%i[r_same r_push r_changed r_ret r_other r_via r_via2 r_rescue r_bang r_uniq r_opt r_to_a].each { |m|
  t(m) { x = r.(); y = FxCopies.send(m, x); [k(y), y.equal?(x)] }
}
t("back") { x = r.(); FxCopies.r_changed(x); k x }
t("or") { x = r.(); [k(FxCopies.r_or(x, true)), k(FxCopies.r_or(x, false))] }
t("nil") { x = r.(); [FxCopies.r_nil(x, true).equal?(x), x] }
t("nil2") { x = r.(); FxCopies.r_nil(x, false) }
t("two") { x = r.(); [FxCopies.r_two(x, x).equal?(x), x] }
t("two2") { x = r.(); y = r.(); [FxCopies.r_two(x, y).equal?(x), x] }
t("frozen") { x = r.().freeze; k FxCopies.r_same(x) }
t("frozen2") { x = r.().freeze; begin; FxCopies.r_changed(x); rescue FrozenError; [:frozen, x.size]; end }
t("yield") { x = r.(); [FxCopies.r_yield(x) { 0 }.equal?(x), x] }
t("yield2") { x = r.(); FxCopies.r_yield(x) { x << 9 } }
t("r_kw") { x = r.(); FxCopies.r_kw(a: x).equal?(x) }
t("h_same") { x = Conf.new.merge!({ a: 1 }); y = FxCopies.h_same(x); [k(y), y.equal?(x)] }
t("h_put") { x = Conf.new.merge!({ a: 1 }); y = FxCopies.h_put(x); [k(y), y.equal?(x), x] }
t("h_list") { k FxCopies.h_list(Conf.new.merge!({ a: 1 }))[0] }
t("h_len") { FxCopies.h_len(Conf.new.merge!({ a: 1 })) }
t("h_to_h") { k FxCopies.h_to_h(Conf.new.merge!({ a: 1 })) }
t("h_adv") { k FxCopies.h_list(Conf.new.merge!({ a: 1 }).to_h)[0] }
t("a_adv") { k FxCopies.o_list(r.().to_a)[0] }
t("m_list") { k FxCopies.m_list(Stack.new([1, "a"]))[0] }
t("plain") { x = [1, 2]; [k(FxCopies.o_list(x)[0]), k(FxCopies.o_ivar(x)), FxCopies.r_changed([1]), FxCopies.o_yield(x) { |y| y }] }
t("plainh") { [FxCopies.h_list({ a: 1 }), FxCopies.h_put({ a: 1 })] }

# only the names that the method calls count
class Sized < Array; def size = 100; def first = 100; end
class Keyed < Hash; def [](k) = 100; end
%i[i_size i_each i_map i_local i_via i_plus i_eq i_blk i_splat r_same r_push].each { |m| t("Sized #{m}") { FxCopies.send(m, Sized.new([1, 2])) } }
%i[h_same h_put h_len].each { |m| t("Keyed #{m}") { FxCopies.send(m, Keyed.new.merge!({ a: 1 })).class } }
class Walked < Array; def each = self; end
%i[i_each i_map i_slice i_ewi i_for i_size].each { |m| t("Walked #{m}") { FxCopies.send(m, Walked.new([1, 2])) } }

class Name < String; def shout = "#{self}!"; end
class Long < String; def size = 100; end
(FxTexts.singleton_methods(false) - %i[given warm new]).sort.each do |m|
  t("Name #{m}") { FxTexts.send(m, Name.new("ab")) }
  t("Long #{m}") { FxTexts.send(m, Long.new("ab")) }
end
t("Name kept") { k FxTexts.kept(Name.new("a"))[0] }
