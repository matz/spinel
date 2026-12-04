class Pt
  def initialize(x) = @x = x
  def show = "pt#{@x}"
end

p catch(Pt.new(1)) { |t| t }.show
r = catch(Pt.new(2)) do |t|
  throw t, t.show + "!"
  :not_reached
end
p r
calls = 0
mk = -> { calls += 1; Pt.new(3) }
p catch(mk.call) { |t| t.show }
p calls
p catch([1, :sym][1]) { |t| throw t, t }
p catch(40 + 2) { |t| t + 1 }
n = catch(Pt.new(5)) do |t|
  catch(Pt.new(6)) { |u| throw t, u.show }
  :inner_done
end
p n
