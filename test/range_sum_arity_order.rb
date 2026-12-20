class Range; def each; raise "walk"; end; end
def get
  p :receiver
  1..3
end
begin
  get.sum(p(:first),p(:second)) { |x| p x }
rescue => e
  p e.message
end
