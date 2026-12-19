class Key
  def to_str = "new\0tail"
end
class Object
  def respond_to_missing?(name, priv)
    p name
    false
  end
end
class R; end
p R.respond_to?(Key.new)
