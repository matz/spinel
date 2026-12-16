# super in a const_missing reaches Module#const_missing: CRuby's NameError
# naming the class the hook runs on, with #name and #receiver.
class Sup
  def self.const_missing(n) = n == :OK ? 1 : super
  def self.get = [OK, (NG rescue $!.message)]
  p OK
  begin
    p NG
  rescue NameError => e
    p e.message, e.name, e.receiver
  end
end
p Sup.get
class Kid < Sup
  def self.k = (NG2 rescue [$!.message, $!.name, $!.receiver])
end
p Kid.k
module Mo
  def self.const_missing(name)
    return :ok if name == :FINE
    super(name)
  end
  def self.r = [FINE, (BAD rescue [$!.class, $!.message, $!.name])]
end
p Mo.r
class Object2
  def self.const_missing(n) = super
end
p (Object2::ZZ rescue $!.message) rescue p $!
