# A visibility word on an inherited method, in a reopening or under a
# run-time condition: a call that runs before the word finds the method
# public, one after it private, and a word that ran in neither way changes
# nothing. Calls in a method body run on either side of the word.
class P
  def go = :go
end
class C < P; end
class D < C; end
def run(o) = (o.go rescue $!.class)
def typed(o = C.new) = (o.go rescue $!.class)
p run(C.new), run(D.new), typed
class C
  private :go
end
p run(C.new), run(D.new), run(P.new), typed
class C
  public :go
end
p run(C.new), run(D.new), typed

class Q
  def hop = :hop
end
class R < Q; end
def hop_of(o) = (o.hop rescue $!.class)
p hop_of(R.new)
if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  class R
    private :hop
  end
end
p hop_of(R.new), hop_of(Q.new)
unless ENV["SPINEL_TEST_UNSET_VARIABLE"]
  class R
    private :hop
  end
end
p hop_of(R.new), hop_of(Q.new)
