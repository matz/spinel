# A refused mode or path leaves the descriptor open.
r, w = IO.pipe
[
  -> { File.new(r.fileno, "w") },
  -> { IO.new(w.fileno, "r") },
  -> { File.open(r.fileno, "rb+", autoclose: false) },
  -> { IO.for_fd(w.fileno, "w+") },
  -> { File.new(w.fileno, "bad") },
  -> { File.new(w.fileno, path: Object.new) },
].each do |open|
  open.call
rescue SystemCallError, TypeError, ArgumentError => e
  p e.class
end
GC.start
w.write("still")
w.close
p r.read, r.closed?
r.close
