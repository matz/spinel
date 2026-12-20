# A class method of a Struct subclass that its Struct.new-made subclasses
# share, with one of them overriding it and calling super (faraday's
# Options.from under ProxyOptions.from): `new` builds the class the call
# runs on, and the update that follows runs that class's copy.
class Opts < Struct
  def self.from(value)
    value ? new.update(value) : new
  end

  def update(obj)
    obj.each { |key, value| send(:"#{key}=", value) unless value.nil? }
    self
  end

  def values_at(*keys)
    keys.map { |key| send(key) }
  end
end

Prox = Opts.new(:uri, :user) do
  def self.from(value)
    value = { uri: value } if value.is_a?(String)
    super
  end
end

Inst = Opts.new(:name, :instrumenter) do
  def name
    self[:name] ||= "request.faraday"
  end
end

a, b = Inst.from(nil).values_at(:name, :instrumenter)
p a, b
p Inst.from({ instrumenter: :x }).values_at(:name, :instrumenter)
p Prox.from("u").values_at(:uri, :user)
p Prox.from({ uri: "v", user: "w" }).class
p Inst.from(nil).class
