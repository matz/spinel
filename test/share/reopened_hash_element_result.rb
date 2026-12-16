# A reopened lookup can return a different String from the stored value.
s = +"original"
h = {"key" => s}
h.fetch("key") << "1"
p s

class Hash
  def fetch(key) = $other
  def [](key) = $other
  def delete(key) = $other
end

$other = +"abc"
h.fetch("key") << "!"
h["key"] << "?"
h.delete("key") << "."
p h, $other
