require_relative "fdcopy"
p FdCopy.copy
p FdCopy.wide
IO.pipe do |r, w|
  p FdCopy.ready(r.fileno, w.fileno)
  w.write("x")
  p FdCopy.ready(r.fileno, w.fileno)
  p FdCopy.partial(w.fileno, w.fileno + 1)
  p FdCopy.partial(w.fileno, 0)
  p FdCopy.partial(w.fileno, 1101)
end
