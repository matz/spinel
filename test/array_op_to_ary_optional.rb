# An Array operator converts its operand through a #to_ary that takes only
# optional parameters, called with none (CRuby's rb_check_array_type)
class Opt
  def to_ary(x = 1) = [x, 2]
end

class Kw
  def to_ary(k: 3) = [k, 4]
end

class Rest
  def to_ary(*r) = [5, r.size]
end

p [0] + Opt.new
p [0] + Kw.new
p [0] + Rest.new
p [1, 2, 9] - Opt.new
p [1, 7] | Kw.new
p [3, 4, 5] & Kw.new
p [5, 0, 6].difference(Rest.new)
p [0].union(Opt.new)
p [1, 2].intersection(Opt.new)
p [1, 2] <=> Opt.new
p [9].concat(Kw.new)
p [9].replace(Rest.new)
