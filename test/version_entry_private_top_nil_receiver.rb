# A call on nil of a top-level def under a run-time condition, in a program
# whose method_missing stands on another class only: nil reaches no hook,
# so the call raises CRuby's NoMethodError, "undefined method" before the
# def runs and "private method ... called" after, literal or maybe nil.
def t
  p yield
rescue NoMethodError => e
  p e.message
end

$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class Z; def pw = :z; end
t { nil.pw }
if $on
  def pw = :w
end
class K; def method_missing(n, *a) = [:mm, n, a]; end

t { nil.pw }
t { nil.pw(1) }
x = ENV["SPINEL_TEST_UNSET_VARIABLE"] ? K.new : nil
t { x.pw }
