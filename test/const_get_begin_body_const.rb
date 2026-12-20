# A bare const_get in a class method reads a constant its class body sets
# in a begin ... end, beside another class's constant of the name.
class Other
  PK = 0
  def self.read = const_get(:PK)
end
class A
  begin PK = 1 end
  def self.read = const_get(:PK)
end
class B
  begin
    nil
  ensure
    PK = 2
  end
  def self.read = const_get(:PK)
end
class C
  begin
    raise "x"
  rescue
    nil
  else
    nil
  end
  def self.read = const_get(:PK)
end
p A.read
p B.read
p Other.read
begin
  C.read
rescue NameError => e
  p e.message
end
