# Array#rindex with a block steps from the length the block leaves, on a typed
# Array too. It went on over the slots past the end, yielding 0 or nil.
def seen(ary)
  s = []
  r = ary.rindex { |x| s << x; yield ary; false }
  p r, s
end
ary = [4, 2, 1, 5, 1, 3]
got = []
p ary.rindex { |x| got << x; ary.clear; false }
p got
ary = [1, 2, 3, 4, 5, 6]
got = []
p ary.rindex { |x| got << x; ary.pop(2) if x == 6; x == 3 }
p got, ary
fl = [1.5, 2.5, 3.5]
gf = []
p fl.rindex { |x| gf << x; fl.clear; false }
p gf
st = %w[a b c d]
gs = []
p st.rindex { |x| gs << x; st.shift(3) if x == "d"; false }
p gs, st
sy = [:a, :b, :c]
gy = []
p sy.rindex { |x| gy << x; sy.push(:z); x == :a }
p gy, sy.size
mx = [1, "b", nil, :d]
gm = []
p mx.rindex { |x| gm << x; mx.clear; false }
p gm
seen([1, 2, 3]) { |a| a.pop }
p [3, 1, 3, 2].rindex { |x| x == 3 }, [].rindex { true }
