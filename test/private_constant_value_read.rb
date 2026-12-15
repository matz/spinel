# A private constant read through a scope a value holds (`k::A`) or
# through `self::A` raises CRuby's NameError, naming the class that holds it

module M
  X = "m"
  private_constant :X
  def self.get = self::X
end

class Base
  X = 10
end

class Kid < Base
  X = 20
  private_constant :X
  def self.get = self::X
  def get = self.class::X
end

class Kid2 < Kid; end

class Open
  X = 30
  private_constant :X
  public_constant :X
end

def read(k)
  k::X
rescue NameError => e
  e.message
end

p read(M)
p read(Base)
p read(Kid)
p read(Kid2)
p read(Open)
p Kid.const_get(:X)
[M, Kid, Kid2].each do |k|
  begin
    p k.get
  rescue NameError => e
    p e.message
  end
end
begin
  Kid2.new.get
rescue NameError => e
  p e.message
end
p defined?(Kid::X)
module M; Y = 3; private_constant :Y; end
class D; include M; end
begin; p D::Y; rescue NameError => e; p e.message; end
m = [M, D][ARGV.size]
begin; p m::Y; rescue NameError => e; p e.message; end
class E; include M; Y = 5; end
k = [E, D][ARGV.size]
p k::Y
module Pp; V = 6; private_constant :V; W = 8; end
class F; prepend Pp; V = 7; end
k = [F, Pp][ARGV.size]
p((k::V rescue $!.message))
p F::W, (k::W)
