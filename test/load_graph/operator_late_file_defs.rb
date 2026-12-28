class Later
  attr_reader :n
  def <=>(o) = n <=> o.n
  def ==(o) = o.is_a?(Later) && n == o.n
end
class Replaced
  def <=>(o) = 9
  def ==(o) = "replaced"
end
