# A bind_call the plan binds to one method that may answer nil, beside
# another bind_call of the name on the superclass.
S = Struct.new(:f)
class V < S
  def f=(v)
    return nil if v > 99
    super(v * 2)
  end
end
v = V.new(0)
p S.instance_method(:f=).bind_call(v, 14)
x = V.instance_method(:f=).bind_call(v, 16)
p x
p [V.instance_method(:f=).bind_call(v, 17), 1]
y = V.instance_method(:f=).bind_call(v, 100)
p y, y.nil?
p V.instance_method(:f=).bind_call(v, 18) + 1
p V.instance_method(:f=).bind_call(v, 101)
