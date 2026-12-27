# NameError#receiver of a constant defined nowhere is the scope the name was
# looked up in: Object for a top-level name, the class of a `K::NAME` path.
def t
  yield
rescue NameError => e
  p [e.name, (e.receiver rescue :norecv)]
end
class K
  def r = B3
end
t { A2 }
t { A2.new }
t { A2.new.public_method(:initialize_copy) }
t { A2.public_method(:new) }
t { K::B4 }
t { K.new.r }
t { Comparable::NOPE }
