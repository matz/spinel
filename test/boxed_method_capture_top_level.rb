# A top-level def belongs to Object. Its self is the captured receiver,
# and the private default only restricts public_method.
class OwnMark
  def self.top_mark(x) = [:own, x]
end
class Plain; end

def top_mark(x) = [self, x]
def top_answer = 42

[OwnMark, Plain, String, 7].each do |v|
  m = v.method(:top_mark)
  p m.name, m.call(1)
  p v.method(:top_answer).call
  begin
    p v.public_method(:top_mark).name
  rescue NameError => e
    p e.message
  end
end
