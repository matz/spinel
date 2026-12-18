class Key
  def to_str
    p :converted
    "ghost\0tail"
  end
end
class Object
  def respond_to_missing?(name, priv)
    name == :"ghost\0tail"
  end
end
class R; end
p R.respond_to?(Key.new)
