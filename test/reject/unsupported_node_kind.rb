# A flip-flop with an Integer literal as an end is a Prism node kind spinel does not compile
# (a bare regexp literal beside it now matches $_ and compiles). The refusal names the kind and where it was
# written, not the internal node id.
def between(i)
  i if (i == 3)..5
end

def matches(line)
  $_ = line
  1 if /fo/
end

p between(4)
p matches("foo")
