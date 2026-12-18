require "erb"
s = "\xFF<&".b.force_encoding("UTF-8")
r = ERB::Util.h(s)
p r, r.encoding, r.valid_encoding?
p ERB::Util.h("plain"), ERB::Util.h("a<b>&\"'"), ERB::Util.h("é<&"), ERB::Util.h("é<&").encoding
s2 = "é<\xFF".dup.force_encoding("UTF-8")
p ERB::Util.h(s2), ERB::Util.h(nil), ERB::Util.h(:"a<"), ERB::Util.h(5)
x = 0
t = ERB.new("<%= x %>")
p t.result_with_hash(x: 1), x
p t.result_with_hash(x: 2), x
p TOPLEVEL_BINDING.local_variable_get(:x)
