# A pattern's deconstruct and deconstruct_keys find no method, and the
# pattern does not match, before their def has run.
class Lp
end
lp = Lp.new
r = []
3.times do |i|
  r << (case lp
        in [a, b] then a * b
        else :no
        end)
  if i == 0
    class Lp
      def deconstruct = [5, 6]
    end
  end
end
p r

class Lq
end
class Hk
end
def m(v)
  case v
  in Lq[Integer => a, b] then [:arr, a, b]
  in {x: Integer => x} then [:hash, x]
  in [[_, b], c] then [:nest, b, c]
  else :no
  end
end
r = []
2.times do |i|
  r << m(Lq.new) << m(Hk.new) << m([[Lq.new, 1], 2])
  r << (Lq.new in [_, _]) << (Hk.new in {x:})
  if i == 0
    class Lq
      def deconstruct = [5, 6]
    end
    class Hk
      def deconstruct_keys(keys) = {x: 9}
    end
  end
end
p r

class Ls
end
ls = Ls.new
r = []
r << (case ls
      in [a, b] then a * b
      else :no
      end)
class Ls
  def deconstruct = [5, 6]
end
r << (case ls
      in [a, b] then a * b
      else :no
      end)
class Ls
  undef_method :deconstruct
end
r << (case ls
      in [a, b] then a * b
      else :no
      end)
p r
