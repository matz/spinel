# A wrapper over Random.bytes or Random.urandom that calls the builtin through an alias runs the builtin.
class << Random
  alias old_bytes bytes
  def bytes(n) = old_bytes(n + 1)
  alias_method :old_urandom, :urandom
  def urandom(n)
    old_urandom(n) + "x"
  end
end
p Random.bytes(4).bytesize, Random.urandom(4).bytesize
p Random.old_bytes(3).bytesize, Random.old_urandom(2).bytesize
def fill(k) = Random.bytes(k).bytesize
p [1, 2].map { |k| fill(k) }
