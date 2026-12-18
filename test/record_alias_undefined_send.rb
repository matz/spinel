def Struct.saved(n) = Base.new(77)
Base = Struct.new(:x)
class << Base
  alias saved []
  def wrap
    send(:saved, 3)
  end
end
p Base.wrap.x
class << Base
  undef saved
end
begin
  p Base.wrap.x
rescue NoMethodError => e
  p e.name
end
