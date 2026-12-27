# A method_missing defined under a run-time condition answers a call only
# once its def ran; before, or where its branch never runs, the call raises
# BasicObject's NoMethodError for the name it called, "private method ...
# called" where a top-level def of that name under a run-time condition
# ran, "undefined method" where none did: direct, through public_send, on
# a builtin's value and with arguments.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

def t
  p yield
rescue NoMethodError => e
  p e.message
end

class Z; def pw = :z; end
class K; end
class L; end
if $on
  class K; def method_missing(n, *a) = [:kmm, n, a]; end
end
class L
  def method_missing(n, *a) = [:lmm, n] unless $on
end
if !$on
  class Integer; def method_missing(n, *a) = [:imm, n]; end
end

t { K.new.pw }
t { L.new.pw }
t { L.new.public_send(:pw, 1) }
t { 1.pw }
def pw = :w if $on
t { K.new.pw(2) }
t { L.new.pw }
t { L.new.public_send(:pw) }
t { 1.pw }
t { L.new.other }
