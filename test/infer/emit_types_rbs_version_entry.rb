# A method the program defines in versions only the run time picks among,
# a define_method under a condition and a module's method an includer
# copies: --emit-types gives the def the signature --emit-rbs writes for
# the method, its versions', and neither gives the entry the compiler
# writes over them.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class C
  define_singleton_method(:s_on) { 1 } if $on
  define_method(:rest) { |a, *r| [a, r] } if $on
end
p C.s_on, (C.s_on(1) rescue $!.class), C.new.rest(1, 2, 3)

module M
  def q = :q
end
class K
  include M
  def method_missing(n, *a) = super
end
k = K.new
pr = proc { module M; private :q; end; nil }
pr.call
p [k.respond_to?(:q), k.send(:q)]

# a version the module defines again in a block, after the include
module V; def a = 1; end
r = []
2.times do |i|
  class L; include V; end
  r << L.new.a
  module V; def a = [2]; end if i == 0
end
p r
