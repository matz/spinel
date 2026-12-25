class A
  class << self
    def f = :old
    alias g f
    def f = :new
  end
end
p A.g
p A.f
