# Inlining renames the C binding of the loop variable. Its slot still
# holds both strings and integers no matter which collection we walk.
def walk
  i = "before"
  p i
  for i in 1..2
    p i
  end
  for i in "a".."b"
    p i
  end
  for i in [3, 4]
    p i
  end
  yield i
end
walk { |last| p last }
