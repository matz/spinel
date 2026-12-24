module M; def a; :m1; end; end
class C
  def self.go?; $0.size > 0; end
  include M if go?
end
p C.new.a
