# Regression coverage for value_may_be_range and array_src_holds_range across
# nested arrays, diamond conditionals, cyclic array locals, and rest params.

def slice_from_array(flag, idx)
  xs = [1..2, 0]
  if false
    cyc = [cyc[0], "z"]
    p "abcd"[cyc[0]]
    cyc2 = [cyc2[0], 1..2]
    p "abcd"[cyc2[0]]
  end
  # No literal range arm here: range provenance must come through xs
  v_arr = flag ? xs[0] : xs[1]
  v_lit = flag ? (idx == 0 ? xs[0] : 1..3) : xs[1]
  ["abcd"[v_arr], "abcd"[v_lit]]
end

def slice_from_rest(str, *args)
  str[args[0]]
end

p slice_from_array(true, 0)
p slice_from_array(true, 1)
p slice_from_array(false, 0)
p slice_from_rest("abcd", 1..2)
p slice_from_rest("abcd", 2)

# Deeply nested conditional/Array indexing must preserve Range provenance
def nested_range_aset(flag, i)
  v = flag ? [
    (flag ? [
      (flag ? [
        (flag ? [1..2, 0][i] : 0), 0
      ][i] : 0), 0
    ][i] : 0), 0
  ][i] : 0
  a = [10, "x", 30, 40]
  a[v] = 9
  a
end

p nested_range_aset(true, 0)
p nested_range_aset(false, 0)

