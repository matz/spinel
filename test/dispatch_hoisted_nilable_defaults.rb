# Boxed dispatch hoisting defaults for nilable Integer and Float parameters.
class HoistIntBox
  def m(seed, a = (Object.new; nil), b = [])
    [seed, a, b]
  end
end

class HoistIntOther
  def m(seed, a = 1, b = [])
    [seed, a, b]
  end
end

hi = HoistIntBox.new
hi.m(0, 7)
hi.m(0, nil)
p [hi, HoistIntOther.new][0].m(1)

class HoistFltBox
  def m(seed, a = (Object.new; nil), b = [])
    [seed, a, b]
  end
end

class HoistFltOther
  def m(seed, a = 1.5, b = [])
    [seed, a, b]
  end
end

hf = HoistFltBox.new
hf.m(0, 2.5)
hf.m(0, nil)
p [hf, HoistFltOther.new][0].m(2)
