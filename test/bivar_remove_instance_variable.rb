# remove_instance_variable on Array, Hash, String, other builtins, boxed
# receivers, and Array/Hash/String subclasses matches CRuby.
def chk(label)
  v = yield
  p [label, :ok, v]
rescue Exception => e
  extra = if e.is_a?(NameError)
            [e.name, e.receiver.class]
          elsif e.is_a?(FrozenError)
            [e.receiver.class]
          else
            []
          end
  p [label, e.class, e.message, extra]
end

a = [1, 2]
a.instance_variable_set(:@x, 10)
a.instance_variable_set(:@y, "val")
p [:arr_before, a.instance_variables, a.instance_variable_defined?(:@x)]
p [:arr_rem_x, a.remove_instance_variable(:@x), a.instance_variables, a.instance_variable_defined?(:@x)]
p [:arr_rem_y, a.remove_instance_variable("@y"), a.instance_variables]
chk(:arr_rem_again) { a.remove_instance_variable(:@x) }
chk(:arr_rem_bad_sym) { a.remove_instance_variable(:x) }
chk(:arr_rem_bad_str) { a.remove_instance_variable("x") }
chk(:arr_rem_bad_type) { a.remove_instance_variable(123) }

h = { k: 1 }
h.instance_variable_set(:@a, 20)
p [:hash_rem, h.instance_variables, h.remove_instance_variable(:@a), h.instance_variables]
chk(:hash_missing) { h.remove_instance_variable(:@a) }
chk(:hash_bad) { h.remove_instance_variable(:"@1") }

s = +"hi"
s.instance_variable_set(:@s, 30)
p [:str_rem, s.instance_variables, s.remove_instance_variable(:@s), s.instance_variables]
chk(:str_missing) { s.remove_instance_variable(:@s) }
chk(:str_bad) { s.remove_instance_variable("bad") }

# Computed names
kn = ARGV.empty? ? :@comp : :@other
a.instance_variable_set(kn, 77)
p [:arr_comp, a.remove_instance_variable(kn), a.instance_variables]
kn_s = ARGV.empty? ? "@comp2" : "@other"
h.instance_variable_set(kn_s, 88)
p [:hash_comp, h.remove_instance_variable(kn_s), h.instance_variables]
s.instance_variable_set(kn, 99)
p [:str_comp, s.remove_instance_variable(kn), s.instance_variables]

# Mutable String stored as ivar value keeps identity when removed
buf = +"abc"
a.instance_variable_set(:@buf, buf)
got = a.remove_instance_variable(:@buf)
got << "!"
p [:buf_shared, buf, got, buf.equal?(got)]

# dup after remove does not carry removed ivar
a.instance_variable_set(:@keep, 1)
a.instance_variable_set(:@drop, 2)
p [:arr_drop, a.remove_instance_variable(:@drop), a.dup.instance_variables]

# Frozen receivers (with ivar set and without)
af = [1]
af.instance_variable_set(:@x, 1)
af.freeze
chk(:af_rem) { af.remove_instance_variable(:@x) }
chk(:af_missing) { af.remove_instance_variable(:@missing) }
chk(:af_bad) { af.remove_instance_variable(:bad) }
chk(:af_type) { af.remove_instance_variable(42) }

hf = { a: 1 }
hf.instance_variable_set(:@x, 1)
hf.freeze
chk(:hf_rem) { hf.remove_instance_variable(:@x) }

sf = +"hello"
sf.instance_variable_set(:@x, 1)
sf.freeze
chk(:sf_rem) { sf.remove_instance_variable(:@x) }
chk(:slit_rem) { "lit".remove_instance_variable(:@x) }
chk(:slit_bad) { "lit".remove_instance_variable(:bad) }

# Immediates and frozen builtins
chk(:int_rem) { 1.remove_instance_variable(:@x) }
chk(:int_bad) { 1.remove_instance_variable(:x) }
chk(:int_type) { 1.remove_instance_variable(123) }
chk(:flt_rem) { 1.5.remove_instance_variable(:@x) }
chk(:nil_rem) { nil.remove_instance_variable(:@x) }
chk(:sym_rem) { :foo.remove_instance_variable(:@x) }
chk(:true_rem) { true.remove_instance_variable(:@x) }
chk(:rng_rem) { (1..3).remove_instance_variable(:@x) }

# Boxed / polymorphic receivers
[a, h, s, [2].freeze, 5, nil].each_with_index do |o, i|
  if i < 3
    o.instance_variable_set(:@p, i + 100)
    p [:poly_ok, i, o.instance_variables, o.remove_instance_variable(:@p), o.instance_variables]
    chk([:poly_missing, i]) { o.remove_instance_variable(:@p) }
  else
    chk([:poly_frozen, i]) { o.remove_instance_variable(:@p) }
    chk([:poly_bad, i]) { o.remove_instance_variable(:bad) }
  end
end

# Array / Hash / String subclasses
class MyArr < Array; end
class MyHash < Hash; end
class MyStr < String; end

ma = MyArr.new([1])
ma.instance_variable_set(:@x, 10)
p [:ma, ma.instance_variables, ma.remove_instance_variable(:@x), ma.instance_variables]
chk(:ma_missing) { ma.remove_instance_variable(:@x) }
chk(:ma_bad) { ma.remove_instance_variable(:x) }
ma.freeze
chk(:ma_frozen) { ma.remove_instance_variable(:@x) }

mh = MyHash.new
mh[:a] = 1
mh.instance_variable_set(:@x, 20)
p [:mh, mh.instance_variables, mh.remove_instance_variable(:@x), mh.instance_variables]
chk(:mh_missing) { mh.remove_instance_variable(:@x) }
mh.freeze
chk(:mh_frozen) { mh.remove_instance_variable(:@x) }

ms = MyStr.new("hi")
ms.instance_variable_set(:@x, 30)
p [:ms, ms.instance_variables, ms.remove_instance_variable(:@x), ms.instance_variables]
chk(:ms_missing) { ms.remove_instance_variable(:@x) }
ms.freeze
chk(:ms_frozen) { ms.remove_instance_variable(:@x) }

# Embedded-NUL literal names raise NameError before FrozenError
def chk_nul(label)
  yield
  p [label, :ok]
rescue Exception => e
  p [label, e.class, e.message.tr("\0", "0"), e.is_a?(NameError) ? e.receiver.class : nil]
end
chk_nul(:af_nul_sym) { [1].freeze.remove_instance_variable(:"@a\0b") }
chk_nul(:af_nul_str) { [1].freeze.remove_instance_variable("@a\0b") }
chk_nul(:int_nul_sym) { 1.remove_instance_variable(:"@a\0b") }
chk_nul(:int_nul_str) { 1.remove_instance_variable("@a\0b") }
chk_nul(:a_nul_sym) { [1].remove_instance_variable(:"@a\0b") }
