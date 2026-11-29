# spinel: reject-unsupported: binding is unsupported
# A top-level def run on another object refuses a bare `binding` as its
# run on main does: CRuby prints Integer here.
public def pv(x) = binding.receiver.class
p 3.pv(1)
