class Hidden
  private :<=>
  def ==(other) = other == :equal
  def inside = [self <=> self, self <=> :equal, self <=> :other]
end
o = Hidden.new
p o.inside, o.respond_to?(:<=>)
class Hidden
  public :<=>
end
p o <=> o, o <=> :equal, o <=> :other
class Wrapped
  def <=>(other) = [:wrapped, super]
  def ==(other) = other == :equal
end
w = Wrapped.new
p w <=> w, w <=> :equal, w <=> :other
class Pretend
  def equal?(other) = true
  def <=>(other) = super
end
p Pretend.new <=> :other
