class Key < String
  def to_sym
    p :unexpected
    :wrong
  end
end
class Object
  def respond_to_missing?(name, priv)
    name == :saved
  end
end
class R
end
key = Key.new("saved")
p R.respond_to?(key)
