class Base
  X = 3
end
class Child < Base
end

p Child::X
class Base
  private_constant :X
end
begin
  p Child::X
rescue NameError => e
  p e.class
end

class Base
  public_constant :X
  private_constant :X if false
end
p Child::X
class Base
  private_constant :X
end
begin
  p Child::X
rescue NameError => e
  p e.class
end
class Child
  X = 5
  private_constant :X if false
end
p Child::X
class Child
  public_constant :X
end
