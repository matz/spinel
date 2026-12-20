# A constant path under a call in the pattern of slice_after and slice_before:
# the call runs before the Enumerator's source is read, so a call that
# empties the source gives [], and one that leaves it gives the partition.
module Pattern
  VALUE = 1
end

def pattern_owner(source)
  source.clear
  Pattern
end

def pattern_quiet(source)
  Pattern
end

source = [1, 2, 3]
p source.each.slice_after(pattern_owner(source)::VALUE).to_a

source2 = [1, 2, 3]
p source2.each.slice_before(pattern_owner(source2)::VALUE).to_a

source3 = [1, 2, 3]
p source3.each.slice_after(pattern_owner(source3)::VALUE..2).to_a

control = [1, 2, 3]
p control.each.slice_after(pattern_quiet(control)::VALUE).to_a
p control.each.slice_before(pattern_quiet(control)::VALUE).to_a
p control.each.slice_after(pattern_quiet(control)::VALUE..2).to_a

def pattern_clearing(source)
  source.clear
  2
end

source4 = [1, 2, 3]
p source4.each.slice_after(pattern_clearing(source4)).to_a
source5 = [1, 2, 3]
p source5.each.slice_before(pattern_clearing(source5)).to_a
