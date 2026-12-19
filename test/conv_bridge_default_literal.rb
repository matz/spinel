# A conversion method called with none of its arguments, whose default is
# an Array literal: the literal's temporaries are built where the default
# runs, also in the bridge that converts an object of unknown class.

class Ta
  def to_int(x = [1, 2])
    x.size
  end
end

class Ts
  def to_str(x = ["k", "1"], y = [2])
    x.join + y.size.to_s
  end
end

class Tf
  def to_f(x = [0.5, 1.0])
    x.sum
  end
end

class Tr
  def to_ary(x = [3, 4])
    x + [5]
  end
end

p [10, 20, 30][Ta.new]
p Integer([Ta.new, 1][0])
p "s" + Ts.new
o = [Ts.new, 1][0]
p "t" + o
p Float(Tf.new)
p Float([Tf.new, 1][0])
a, b, c = Tr.new
p [a, b, c]
