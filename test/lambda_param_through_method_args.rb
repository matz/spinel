UP = ->(s) { s.upcase }
INC = ->(n) { n + 1 }
SAME = ->(s) { s.upcase }

def pick(flag) = flag ? UP : INC
def same(n) = n > 0 ? SAME : SAME

class Table
  HANDLERS = { text: UP, number: INC }

  def lookup(kind, extra = nil)
    kind == :text ? UP : INC
  end
end

p pick(true).call("ab"), pick(false).call(4)
p same(1).call("arg")
p Table.new.lookup(:text).call("cd"), Table.new.lookup(:number, 1).call(7)
