# A plain begin in a singleton class body is its statements there: an
# include in it mixes into the singleton class.
module Named
  def label = "svc"
end
module Tagged
  def tag = :t
end
class Svc; end
class << Svc
  begin
    include Named
  end
end
p Svc.label
class Other
  class << self
    begin
      include Tagged
      def own = 1
    end
    begin; end
  end
end
p Other.tag, Other.own
class Late; end
module Setup
  class << Late
    begin include Named end
  end
end
p Late.label
