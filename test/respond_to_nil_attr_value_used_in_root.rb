# respond_to? on nil, held in a value that may be an Integer or a Float,
# of an attr reader or writer a reopening of Object (or NilClass) made
# with the attr call's value used, answers true as for a statement form.
class Object
  x = attr_writer :aw
  y = [attr_reader(:ar)]
end
class NilClass
  z = attr_reader :nr
end
def mk(f) = f ? 7 : nil
def mf(f) = f ? 1.5 : nil
p mk(false).respond_to?(:aw=)
p mk(false).respond_to?(:ar)
p mf(false).respond_to?(:ar)
p mk(false).respond_to?(:nr)
p mk(true).respond_to?(:aw=)
p mk(false).respond_to?(:zz)
p mk(true).respond_to?(:nr)
