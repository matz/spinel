# remove_instance_variable on builtins in a program with no instance_variable_set
# (no builtin ivar table allocated): raises NameError, TypeError, or FrozenError
# in CRuby's precedence order.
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

a = [1]
h = { k: 1 }
s = +"hi"
dyn_ok = ARGV.empty? ? :@x : :@y
dyn_bad = ARGV.empty? ? :bad : :bad2
dyn_num = ARGV.empty? ? 123 : :@x

chk(:a_miss) { a.remove_instance_variable(:@x) }
chk(:a_dyn_miss) { a.remove_instance_variable(dyn_ok) }
chk(:a_bad) { a.remove_instance_variable(:bad) }
chk(:a_dyn_bad) { a.remove_instance_variable(dyn_bad) }
chk(:a_type) { a.remove_instance_variable(dyn_num) }
chk(:af_miss) { [1].freeze.remove_instance_variable(:@x) }
chk(:af_dyn) { [1].freeze.remove_instance_variable(dyn_ok) }
chk(:af_bad) { [1].freeze.remove_instance_variable(:bad) }
chk(:h_miss) { h.remove_instance_variable(:@x) }
chk(:hf_miss) { { k: 1 }.freeze.remove_instance_variable(:@x) }
chk(:s_miss) { s.remove_instance_variable(:@x) }
chk(:slit_miss) { "hi".remove_instance_variable(:@x) }
chk(:slit_bad) { "hi".remove_instance_variable(:bad) }
chk(:int_miss) { 1.remove_instance_variable(:@x) }
chk(:int_bad) { 1.remove_instance_variable(:bad) }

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
