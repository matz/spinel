# A literal `method` the program writes only as a Hash's key or a send's first argument still names a method where a block or a
# send of the program's own hands it on.
class Box
  def add(n) = n + 1
end

class Source
  def public_send(n, *a) = n
end

b = Box.new
p({ other: 0 }.fetch(:method) { |key| b.send("#{key}", :add).call(4) })
name = Source.new.public_send(:method)
p b.send("#{name}", :add).call(6)
