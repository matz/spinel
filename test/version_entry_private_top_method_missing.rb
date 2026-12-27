# A call with a receiver of a top-level def that runs under a run-time
# condition, of a name another class's def also answers, finds no method
# whether or not the def ran (it is private): the receiver's
# method_missing answers it, typed, boxed or maybe nil, with arguments,
# through public_send, in a block and twice in one statement, and a
# receiver whose class has none raises NoMethodError, as CRuby.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class Z; def pw = :z; end
if $on
  def pw = :w
end
class K; def method_missing(n, *a) = [:mm, n, a]; end
class I; end

def t
  p yield
rescue NoMethodError => e
  p [e.class, e.name]
end

t { K.new.pw }
t { K.new.pw(1, 2) }
t { K.new.public_send(:pw) }
t { [K.new.pw, K.new.pw(3)] }
t { [1].map { K.new.pw } }
[K.new, I.new, 1].each { |o| t { o.pw } }
x = ENV["SPINEL_TEST_UNSET_VARIABLE"] ? nil : K.new
t { x.pw }
t { Z.new.pw }
