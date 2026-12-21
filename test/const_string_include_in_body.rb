module Empty; end
module Labels
  X = "module" if ARGV.empty?
end
class Parent
  X = "parent"
end
class Child < Parent
  def self.read
    Child::X
  end
  p read
  p Child::X, Child.const_get(:X)
  begin
    include Labels, Empty
  end
  p read
  p Child::X, Child.const_get(:X)
end

# Reverse the arguments. Both includes must take effect at the call.
class Other < Parent
  def self.read
    Other::X
  end
  p read
  include Empty, Labels
  p read
end
