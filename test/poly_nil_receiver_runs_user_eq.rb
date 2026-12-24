class G; def ==(o) = :custom; end
def none = nil
def a(p) = p == none
p a(nil), a(G.new)
