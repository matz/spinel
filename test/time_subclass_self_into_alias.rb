# Time.at by an alias takes no Time subclass object, so the `self` call keeps its plain Time.
T = Time
class Stamp < Time; end
class Time
  def me = self
end
p T.at(Stamp.at(1).me).to_i
