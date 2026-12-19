H = Hash
class Class
  protected
  def new(*) = :custom
end
class Foo
  def self.make
    Hash.new
  end
  def self.via_alias
    H.new
  end
end
module Mod
  def self.make
    H.new
  end
end
p Foo.make, Foo.via_alias
begin
  p Mod.make
rescue NoMethodError => e
  p e.name, e.receiver
end
begin
  p H.new
rescue NoMethodError => e
  p e.name, e.receiver
end
