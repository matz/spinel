# A `case` that tests a Regexp as an earlier parameter default runs before a
# later default reads the match state it set.
def h2(a = (case "x" when /x/ then 1 else 0 end), b = $~)
  p a
  p b.class
end
h2

PAT = /y/
def h6(a = (case "y" when PAT then 1 else 0 end), b = $~)
  p a
  p b.class
end
h6

def h3(a = (if "z" =~ /z/ then 1 else 0 end), b = $~)
  p a
  p b.class
end
h3
