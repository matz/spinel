# A class-side method_missing and a public Object method that may not exist
# yet when the call runs: CRuby calls the method only once its def has run.

# A call in a method body that runs before a later Object def, and after it.
class KB; def self.method_missing(n, *a) = "mm:#{n}:#{a.inspect}"; end
def call_kb = KB.cm_h
def call_kb_args = KB.cm_i(1, 2)
puts call_kb
puts call_kb_args
class Object
  def cm_h = "object h"
  def cm_i(x, y) = "object i #{x + y}"
end
puts call_kb
puts call_kb_args

# A subclass inherits the class-side hook.
class KC < KB; end
def call_kc = KC.cm_j
puts call_kc
class Object; def cm_j = "object j"; end
puts call_kc

# A class with no hook still raises before the def.
class KD; end
def call_kd = KD.cm_k
begin
  call_kd
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end
class Object; def cm_k = "object k"; end
puts call_kd

# An instance's own call is unchanged.
puts Object.new.cm_h

# A hook made after the method that calls is defined: the call raises until the def has run.
class KE; end
def call_ke
  KE.cm_l
rescue NoMethodError => e
  "NoMethodError #{e.name}"
end
puts call_ke
class KE; def self.method_missing(n, *a) = "mm:#{n}"; end
class Object; def cm_l = "object l"; end
puts call_ke

# A private class-side hook answers too.
class KG
  class << self
    private def method_missing(n, *a) = "private mm:#{n}"
  end
end
def kg_call = KG.cm_p
puts kg_call
class Object; def cm_p = "object p"; end
puts kg_call
