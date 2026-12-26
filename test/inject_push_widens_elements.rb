# A fold whose method stores into its accumulator (`inject(:<<)`) stores the
# elements into the first of them, or into the seed: those Arrays hold every
# kind they are given.
p [[1], [2]].inject(:<<)
p [[1], [2]].inject(&:<<)
p [[1], [2], [3]].reduce(:push)
p [[1], [2]].inject(:unshift)
p [["a"], ["b"]].inject(:<<)
p [[1], 2, "x"].inject(:<<)

# the first element is the accumulator itself
a = [[1], [2], [3]]
r = a.inject(:<<)
p r
p a
p r.equal?(a[0])

# a seed
p [[1], [2]].inject([0], :<<)
s = [0]
p [1, 2].inject(s) { |m, x| m << "s#{x}" }
p s

# the Array a method answers, and one a method is given
def rows = [[1], [2]]
p rows.inject(:<<)
p rows.inject { |m, x| m << x }
z = rows
p z.inject { |m, x| m << [x] }
p z

def fold(t) = t.reduce(:<<)
p fold([[1.5], [2.5]])
p fold([[:a], [3]])

# the accumulator is what the block answered before
p [[1], [2], [3]].inject { |m, x| m << "x"; [9] }

# a fold that stores nothing keeps its Arrays of Integers
p [[1, 2], [2, 3]].inject(:&)
p [[1, 2], [2, 3]].inject { |m, x| m | x }
def held_rows
  a = [1]
  [a, [2]]
end
p held_rows.inject { |x, y| x << y }
def held_rows2
  a = [3]
  b = [4]
  [a, b]
end
p held_rows2.inject(:<<)
def held_rows3
  a = [5]
  r = [a, [6]]
  r
end
p held_rows3.inject(:push)
