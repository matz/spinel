class Hash
  def uniq; "my-uniq"; end
  def minmax; "my-minmax"; end
  def sort; "my-sort"; end
end
h = {a: 1, b: 2}
puts h.uniq
puts h.minmax
puts h.sort
