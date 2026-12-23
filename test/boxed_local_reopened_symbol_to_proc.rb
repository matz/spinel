# A program's own Symbol#to_proc is what `x.to_proc` of a local runs.
class Symbol
  def to_proc = proc { |*| [:re, self] }
end
class R
  def nm = "nm"
end

o = [{ k: :nm }, { k: 4 }]
x = o[0][:k]
p x.to_proc.call(R.new)
