# A parameter whose default is `{}`, whose method writes values of two types
# under Symbol (or String) keys and hands it to a method that also takes a
# Hash of mixed keys: the default's narrowing and the kind its group of
# slots shares undid each other every round, up to the round cap (the
# infer-test check in the Makefile reads the warning).
module Sym
  def self.instrument(payload = {})
    payload[:error] = "x"
    payload[:object] = 1
    Sym.publish(payload)
  end

  def self.publish(payload)
    puts payload.size, payload[:error].inspect, payload[:object].inspect
  end
end

module Str
  def self.instrument(payload = {})
    payload["error"] = "x"
    payload["object"] = 1
    Str.publish(payload)
  end

  def self.publish(payload)
    puts payload.size, payload["error"].inspect, payload["object"].inspect
  end
end

Sym.publish({ "a" => 1, b: "x" })
Sym.instrument
Sym.instrument({ other: 2.5 })
Str.publish({ "a" => 1, b: "x" })
Str.instrument
Str.instrument({ "other" => nil })

# the same between methods of the top level, called bare
def record(payload = {})
  payload[:a] = 1
  payload[:b] = "s"
  sink(payload)
end

def sink(h)
  puts h.size, h[:a].inspect, h[:b].inspect
end

record
sink({ "k" => 1, :z => "z" })
