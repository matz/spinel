class Peer; def size = 91; end
def show(v) = p(v.size)
v = [+"abc", Peer.new][0]
$i = 0
2.times do
  show(v)
  $i += 1
  class String
    def size = 5 if $i == 1
  end
end
class String; def size = 7; end
show(v)
