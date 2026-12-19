# A define_method loop whose block writes a local of its own: each run has
# its own w, which the method's block captures; unrolled copies would share
# one, so the loop is left as written and refused. (CRuby: "aa", "bb".)
class C
  %i[a b].each do |name|
    w = name.to_s * 2
    define_method(:"#{name}_w") { w }
    define_method(:"#{name}_k") { defined?(name) }
  end
end
p C.new.a_w, C.new.b_w, C.new.a_k
