# A String subclass with binary content keeps its class and its bytes.
# Its expected file is not CRuby's answer: psych 5.3.1 writes no class for
# such a String, and 5.5.5 loads other bytes.
require "yaml"

class St < String; end
["\xFF".b, "é".b, "abc".b].each do |s|
  yaml = Psych.dump(St.new(s))
  r = Psych.unsafe_load(yaml)
  puts yaml
  p r.class, r.bytes == s.bytes
end
