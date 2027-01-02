# A subclass's instance method does `def self.m`, and a superclass method
# calls a bare m: the subclass instance that ran the def runs its own m.
class B
  def show
    m
  end
end
class S < B
  def setup
    def self.m = "single"
  end
end
s = S.new
s.setup
puts s.show
