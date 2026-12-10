# spinel: not-cruby -- CRuby answers :base then :m; Spinel reads the constant as before the include for both calls
# A wrapper method calls a class method before the first direct call of it,
# and an include comes between. The call's const_get is compiled once, and
# the include is placed after the wrapper's first run, so both reads take
# the superclass's constant (const_get_resolve_at keeps the superclass walk
# where the record cannot prove the mixins ran before the call). CRuby
# answers the module's constant at the second call.
module M; X = :m; end
class Base; X = :base; end
class K < Base
  def self.find = K.const_get(:X)
end
def wrap = K.find
p wrap
class K; include M; end
p K.find
