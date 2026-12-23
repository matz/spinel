f = lambda { |s| s + "!" }.tap { }
p f.call("d")
class Other
  def tap = nil
end

g = proc { |s| s + "?" }.tap { }
p g.call("hello")
p Other.new.tap
