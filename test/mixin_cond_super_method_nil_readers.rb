# A Method's readers past the last super_method, where a mixin under a
# condition decides how long the chain is: where it did not run, the
# super_method is nil, and its readers raise NoMethodError for nil, as in
# CRuby
module M; def m = [:m, super]; end
class B; def m = :b; end
class K < B
  def m = [:k, super]
  include M if ARGV.size > 3
end
class J < B
  def m = [:j, super]
  include M if ARGV.empty?
end
s = K.new.method(:m).super_method.super_method
p s.nil?
p((s.owner rescue $!.message))
p((s.original_name rescue $!.message))
p((s.source_location.class rescue $!.message))
p((s.arity rescue $!.message))
p((s.parameters rescue $!.message))
t = J.new.method(:m).super_method.super_method
p t.nil?, t.owner, t.source_location.class, t.arity, t.parameters
p K.new.m, J.new.m
