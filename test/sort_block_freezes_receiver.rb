# A block that freezes the Array `sort!` is sorting raises and leaves the
# elements.
def sorted(list)
  boxed = [list, 1][0]
  begin
    boxed.sort! { |x, y| list.freeze; x <=> y }
  rescue FrozenError => e
    p e.class
  end
  p list
end

sorted [:c, :a, :b]
sorted [3, 1, 2]
sorted [2.5, 1.0]
sorted %w[b a]
