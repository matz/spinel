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
    include Labels
  end
  p read
  p Child::X, Child.const_get(:X)
end
