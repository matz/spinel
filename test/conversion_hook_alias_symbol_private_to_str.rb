# A def of == through a sure alias of Symbol, with a private to_str there and a public one on Object:
# String#== asks no value of Symbol, so the compare runs.
class Object
  def to_str = "obj"
end
S = Symbol
class S
  private def to_str = "sym"
  def ==(o) = true
end
p("a" == :b)
