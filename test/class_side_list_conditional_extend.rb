module M; def mm; :mm; end; end
class A
  def self.s1; end
  extend M if ARGV.empty?
end
class C
  def self.setup; extend M; end
end
C.setup
p A.respond_to?(:mm), A.singleton_methods.sort
p C.respond_to?(:mm), C.singleton_methods.sort
