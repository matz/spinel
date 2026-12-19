class Key
  def to_str; p :converted; "saved"; end
  def to_sym = :incorrect
end
class Object
  def respond_to_missing?(name, priv)
    name == :saved
  end
end
class R
end
p R.respond_to?(Key.new)
