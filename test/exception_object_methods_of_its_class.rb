# A rescued exception answers hash, eql?, <=>, frozen?, dup and Object's other
# methods by its own class's definition; one whose class has none, by Object's.
class My < StandardError
  def hash = 7
  def eql?(o) = o.is_a?(StandardError) && message == o.message
  def equal?(o) = "eq"
  def <=>(o) = o.is_a?(Integer) ? 5 : nil
  def =~(o) = "match #{o}"
  def ! = "not"
  def object_id = 9
  def nil? = "nil?"
  def frozen? = "no"
  def instance_of?(k) = "io #{k}"
  def respond_to?(n, all = false) = n == :zork || super
  def itself = [message]
  def dup = "dup"
  def clone = "clone"
  def freeze = :frozen
end
class Kid < My; end
def get(k, m = "a")
  raise k, m
rescue => x
  x
end
a = get(My)
b = get(RuntimeError)
k = get(Kid, "b")
p a.hash, k.hash, b.hash == b.hash, b.hash == 7
p a.eql?(b), a.eql?(k), b.eql?(a), b.eql?(b), a.eql?(1)
p a.equal?(1), b.equal?(b), b.equal?(a)
p (a <=> 1), (a <=> a), (a <=> b), (b <=> b), (b <=> 1)
p a =~ 3, !a, !b, a.object_id, a.nil?, b.nil?
p a.frozen?, b.frozen?, a.instance_of?(My), b.instance_of?(RuntimeError)
p a.respond_to?(:zork), a.respond_to?(:message), a.respond_to?(:nope), b.respond_to?(:zork), b.respond_to?(:message)
p a.itself, b.itself.message, a.dup, b.dup.message, a.clone, b.clone.class, a.freeze, b.freeze.message
n = b.cause
p n&.hash, a&.hash, a&.dup
z = [a, b].map { |v| v.dup }
p z[0], z[1].message
