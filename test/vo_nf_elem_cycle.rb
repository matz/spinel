# Regression coverage for nf_elem across mutually recursive array-returning
# methods, re-entrant nf_expr/nf_elem cycles, and flat_map next-value arrays.

class HolderA
  def initialize(arr)
    @arr = arr
  end

  def read_all
    @arr.map { |x| x.nil? ? "NIL" : x.upcase }
  end
end

class HolderB
  def initialize(arr)
    @arr = arr
  end

  def read_all
    @arr.map { |x| x.nil? ? "NIL" : x.upcase }
  end
end

def rec_a(n)
  if n > 0
    rec_b(n - 1)
  else
    [nil, "ok"]
  end
end

def rec_b(n)
  if n > 0
    rec_a(n - 1)
  else
    ["b"]
  end
end

p HolderA.new(rec_a(0)).read_all
p HolderB.new(rec_b(1)).read_all

# Re-entrant nf_expr -> nf_elem cycle where b calls a before a's nil arm
def re_a(flag)
  [flag ? re_b(false).first : nil]
end

def re_b(flag)
  [flag ? re_a(false).first : "z"]
end

p re_a(false).map { |x| x.nil? ? "NIL" : x.upcase }
p re_b(true).map { |x| x.nil? ? "NIL" : x.upcase }

# Distinct block params across methods so nf_expr cycle taint cannot hide
# behind shared top-level block param `x`.
def check_re_a
  re_a(false).map { |xa| xa.nil? ? "NIL" : xa.upcase }
end

def check_re_b
  re_b(true).map { |xb| xb.nil? ? "NIL" : xb.upcase }
end

p check_re_a
p check_re_b

# Mutual at(0) cycle where nf_expr NF_BUSY meets re-entrant nf_elem
def at_a(flag)
  [flag ? at_b(false).at(0) : "a"]
end

def at_b(flag)
  [flag ? at_a(false).at(0) : nil]
end

p at_a(true).map { |fa| fa.nil? ? "NIL" : fa.upcase }
p at_b(false).map { |fb| fb.nil? ? "NIL" : fb.upcase }

src = [nil, "x"]
fm = [0, 1].flat_map do |i|
  next src if i == 0
  ["y"]
end
p fm.map { |x| x.nil? ? "NIL" : x.upcase }
