# The block argument of a computed send that may be nil: the call it reaches is then the one without a block, also in
# a method that hands its own `&` on.
class W
  def one(*a, &) = [:one, a, [1, 2].map(&).class]
  def two(&b) = [1, 2].map(&b).class
end
class U; end
def try = p((yield rescue [$!.class, $!.message.sub(/0x\h+/, "")]))

blocks = [nil, proc { |x| x }]
first = blocks[0]
[W.new, [3]].each do |r|
  %i[one two size].each do |n|
    try { r.send(n, &first) }
    try { r&.send(n, &first) }
    blocks.each { |b| try { r.public_send(n.to_s, &b) } }
  end
end
%i[one other].each { |n| try { W.new.send(n, *[1], &first) } }
