# spinel: gc-stress
# The rest array and keyword hash both escape into the captured block.
class Capture
  def call(*args, label: +"default", **opts)
    result = -> { [args, label, opts] }
    label << "!"
    result.call
  end
end

class Other
end

def pick(n) = n == 1 ? Capture.new : Other.new

s = +"given"
p pick(1).call(1, 2, label: s, a: 3)
p s
p pick(1).call(4, b: 5)
